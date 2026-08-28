#include "network.h"

#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <shellapi.h>
#include <setupapi.h>
#include <devguid.h>

#include <algorithm>
#include <array>
#include <cwctype>
#include <memory>
#include <set>
#include <sstream>

namespace {

std::wstring SockaddrToString(const SOCKADDR* address) {
    if (!address) return L"";
    wchar_t buffer[INET6_ADDRSTRLEN] = {};
    if (address->sa_family == AF_INET) {
        const auto* in = reinterpret_cast<const SOCKADDR_IN*>(address);
        if (InetNtopW(AF_INET, const_cast<IN_ADDR*>(&in->sin_addr), buffer,
                      static_cast<DWORD>(std::size(buffer)))) {
            return buffer;
        }
    } else if (address->sa_family == AF_INET6) {
        const auto* in6 = reinterpret_cast<const SOCKADDR_IN6*>(address);
        if (InetNtopW(AF_INET6, const_cast<IN6_ADDR*>(&in6->sin6_addr), buffer,
                      static_cast<DWORD>(std::size(buffer)))) {
            return buffer;
        }
    }
    return L"";
}

std::wstring PrefixToMask(ULONG prefixLength) {
    if (prefixLength > 32) return L"";
    const ULONG mask = prefixLength == 0 ? 0 : htonl(0xffffffffUL << (32 - prefixLength));
    IN_ADDR in{};
    in.S_un.S_addr = mask;
    wchar_t buffer[INET_ADDRSTRLEN] = {};
    return InetNtopW(AF_INET, &in, buffer, static_cast<DWORD>(std::size(buffer)))
        ? std::wstring(buffer) : L"";
}

bool IsGlobalOrUniqueLocal(const std::wstring& address) {
    if (address.empty()) return false;
    IN6_ADDR parsed{};
    if (InetPtonW(AF_INET6, address.c_str(), &parsed) != 1) return false;
    if (IN6_IS_ADDR_LOOPBACK(&parsed) || IN6_IS_ADDR_LINKLOCAL(&parsed) ||
        IN6_IS_ADDR_MULTICAST(&parsed) || IN6_IS_ADDR_UNSPECIFIED(&parsed)) {
        return false;
    }
    return true;
}

std::wstring Quote(const std::wstring& value) {
    std::wstring safe = value;
    safe.erase(std::remove(safe.begin(), safe.end(), L'"'), safe.end());
    return L"\"" + safe + L"\"";
}

std::wstring WindowsErrorMessage(DWORD error) {
    wchar_t* raw = nullptr;
    const DWORD count = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&raw), 0, nullptr);
    std::wstring message = count && raw ? std::wstring(raw, count) : L"未知错误";
    if (raw) LocalFree(raw);
    while (!message.empty() && (message.back() == L'\r' || message.back() == L'\n')) {
        message.pop_back();
    }
    return message;
}

struct CommandResult {
    DWORD exitCode = static_cast<DWORD>(-1);
    std::wstring error;
};

CommandResult RunNetsh(const std::wstring& arguments) {
    wchar_t systemDir[MAX_PATH] = {};
    if (!GetSystemDirectoryW(systemDir, MAX_PATH)) {
        return {static_cast<DWORD>(-1), L"无法定位 Windows 系统目录。"};
    }
    std::wstring executable = std::wstring(systemDir) + L"\\netsh.exe";
    std::wstring commandLine = Quote(executable) + L" " + arguments;
    std::vector<wchar_t> writable(commandLine.begin(), commandLine.end());
    writable.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};

    if (!CreateProcessW(executable.c_str(), writable.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        const DWORD error = GetLastError();
        return {static_cast<DWORD>(-1),
                L"无法启动 netsh：" + WindowsErrorMessage(error)};
    }

    const DWORD wait = WaitForSingleObject(process.hProcess, 30000);
    DWORD exitCode = static_cast<DWORD>(-1);
    if (wait == WAIT_TIMEOUT) {
        TerminateProcess(process.hProcess, 1460);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return {1460, L"netsh 执行超过 30 秒，已终止。"};
    }
    GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (exitCode != 0) {
        return {exitCode, L"netsh 返回错误代码 " + std::to_wstring(exitCode)};
    }
    return {0, L""};
}

bool RunStep(const std::wstring& label, const std::wstring& args,
             std::wstringstream& detail) {
    const CommandResult result = RunNetsh(args);
    detail << label << L"：" << (result.exitCode == 0 ? L"成功" : L"失败");
    if (!result.error.empty()) detail << L"（" << result.error << L"）";
    detail << L"\r\n";
    return result.exitCode == 0;
}

bool IsValidAddress(int family, const std::wstring& text) {
    if (text.empty()) return false;
    if (family == AF_INET) {
        IN_ADDR address{};
        return InetPtonW(AF_INET, text.c_str(), &address) == 1;
    }
    IN6_ADDR address{};
    return InetPtonW(AF_INET6, text.c_str(), &address) == 1;
}

bool IsContiguousMask(const std::wstring& text) {
    IN_ADDR address{};
    if (InetPtonW(AF_INET, text.c_str(), &address) != 1) return false;
    ULONG mask = ntohl(address.S_un.S_addr);
    bool sawZero = false;
    for (int bit = 31; bit >= 0; --bit) {
        const bool one = (mask & (1UL << bit)) != 0;
        if (!one) sawZero = true;
        else if (sawZero) return false;
    }
    return true;
}

bool IsPhysicalType(ULONG type) {
    return type == IF_TYPE_ETHERNET_CSMACD || type == IF_TYPE_IEEE80211;
}

bool IsHardwareInterface(ULONG interfaceIndex) {
    MIB_IF_ROW2 row{};
    row.InterfaceIndex = interfaceIndex;
    if (GetIfEntry2(&row) != NO_ERROR) {
        // Very old or unusual drivers may not expose MIB_IF_ROW2 correctly.
        // In that case, retain the Ethernet/Wi-Fi type check as a fallback.
        return true;
    }
    return row.InterfaceAndOperStatusFlags.HardwareInterface != 0;
}

std::wstring ToLower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](wchar_t ch) { return static_cast<wchar_t>(towlower(ch)); });
    return value;
}

std::wstring AdapterNameToWide(const char* value) {
    if (!value) return L"";
    std::wstring result;
    while (*value) {
        result.push_back(static_cast<unsigned char>(*value));
        ++value;
    }
    return result;
}

bool IsPhysicalEnumerator(const std::wstring& enumerator) {
    const std::wstring normalized = ToLower(enumerator);
    return normalized == L"pci" || normalized == L"usb" ||
           normalized == L"pcmcia" || normalized == L"sd";
}

std::set<std::wstring> EnumeratePhysicalInstanceIds() {
    std::set<std::wstring> instanceIds;
    HDEVINFO devices = SetupDiGetClassDevsW(
        &GUID_DEVCLASS_NET, nullptr, nullptr, DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE) return instanceIds;

    SP_DEVINFO_DATA device{};
    device.cbSize = sizeof(device);
    for (DWORD index = 0; SetupDiEnumDeviceInfo(devices, index, &device);
         ++index) {
        wchar_t enumerator[128] = {};
        DWORD propertyType = 0;
        if (!SetupDiGetDeviceRegistryPropertyW(
                devices, &device, SPDRP_ENUMERATOR_NAME, &propertyType,
                reinterpret_cast<PBYTE>(enumerator), sizeof(enumerator),
                nullptr) ||
            !IsPhysicalEnumerator(enumerator)) {
            continue;
        }

        HKEY key = SetupDiOpenDevRegKey(
            devices, &device, DICS_FLAG_GLOBAL, 0, DIREG_DRV, KEY_READ);
        if (key == INVALID_HANDLE_VALUE) continue;
        wchar_t instanceId[256] = {};
        DWORD type = 0;
        DWORD size = sizeof(instanceId);
        if (RegQueryValueExW(
                key, L"NetCfgInstanceId", nullptr, &type,
                reinterpret_cast<LPBYTE>(instanceId), &size) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ) &&
            instanceId[0] != L'\0') {
            instanceIds.insert(ToLower(instanceId));
        }
        RegCloseKey(key);
    }
    SetupDiDestroyDeviceInfoList(devices);
    return instanceIds;
}

std::wstring StatusText(IF_OPER_STATUS status) {
    switch (status) {
        case IfOperStatusUp: return L"已连接";
        case IfOperStatusDown: return L"已断开";
        case IfOperStatusDormant: return L"休眠";
        case IfOperStatusNotPresent: return L"设备不存在";
        case IfOperStatusLowerLayerDown: return L"下层链路断开";
        case IfOperStatusTesting: return L"测试中";
        default: return L"未知";
    }
}

}  // namespace

bool IsRunningAsAdministrator() {
    BOOL isMember = FALSE;
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID adminGroup = nullptr;
    if (AllocateAndInitializeSid(&authority, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0,
                                 &adminGroup)) {
        CheckTokenMembership(nullptr, adminGroup, &isMember);
        FreeSid(adminGroup);
    }
    return isMember == TRUE;
}

std::vector<AdapterInfo> EnumeratePhysicalAdapters(std::wstring& error) {
    error.clear();
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer(size);
    ULONG flags = GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS |
                  GAA_FLAG_INCLUDE_ALL_INTERFACES;
    ULONG result = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
        reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &size);
    if (result == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        result = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
            reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &size);
    }
    if (result == ERROR_INVALID_PARAMETER) {
        flags = GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS;
        size = static_cast<ULONG>(buffer.size());
        result = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr,
            reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &size);
    }
    if (result != NO_ERROR) {
        error = L"读取网卡信息失败：" + WindowsErrorMessage(result);
        return {};
    }

    std::vector<AdapterInfo> adapters;
    const std::set<std::wstring> physicalInstanceIds =
        EnumeratePhysicalInstanceIds();
    for (auto* current = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
         current; current = current->Next) {
        if (!IsPhysicalType(current->IfType) ||
            !IsHardwareInterface(current->IfIndex)) {
            continue;
        }
        if (!physicalInstanceIds.empty()) {
            const std::wstring instanceId =
                ToLower(AdapterNameToWide(current->AdapterName));
            if (physicalInstanceIds.find(instanceId) ==
                physicalInstanceIds.end()) {
                continue;
            }
        }
        AdapterInfo info;
        info.ipv4Index = current->IfIndex;
        info.ipv6Index = current->Ipv6IfIndex ? current->Ipv6IfIndex : current->IfIndex;
        info.name = current->FriendlyName ? current->FriendlyName : L"未命名网卡";
        info.description = current->Description ? current->Description : L"";
        info.status = StatusText(current->OperStatus);
        info.enabled = current->OperStatus != IfOperStatusNotPresent;

        for (auto* unicast = current->FirstUnicastAddress; unicast;
             unicast = unicast->Next) {
            const SOCKADDR* address = unicast->Address.lpSockaddr;
            const std::wstring text = SockaddrToString(address);
            if (!address || text.empty()) continue;
            if (address->sa_family == AF_INET && info.ipv4Address.empty()) {
                info.ipv4Address = text;
                info.ipv4Mask = PrefixToMask(unicast->OnLinkPrefixLength);
            } else if (address->sa_family == AF_INET6 && IsGlobalOrUniqueLocal(text)) {
                info.removableIpv6Addresses.push_back(text);
                if (info.ipv6Address.empty()) {
                    info.ipv6Address = text;
                    info.ipv6Prefix = std::to_wstring(unicast->OnLinkPrefixLength);
                }
            }
        }

        for (auto* gateway = current->FirstGatewayAddress; gateway;
             gateway = gateway->Next) {
            const SOCKADDR* address = gateway->Address.lpSockaddr;
            const std::wstring text = SockaddrToString(address);
            if (!address || text.empty()) continue;
            if (address->sa_family == AF_INET && info.ipv4Gateway.empty())
                info.ipv4Gateway = text;
            else if (address->sa_family == AF_INET6 && info.ipv6Gateway.empty())
                info.ipv6Gateway = text;
        }

        for (auto* dns = current->FirstDnsServerAddress; dns; dns = dns->Next) {
            const SOCKADDR* address = dns->Address.lpSockaddr;
            const std::wstring text = SockaddrToString(address);
            if (!address || text.empty()) continue;
            if (address->sa_family == AF_INET) {
                if (info.ipv4DnsPrimary.empty()) info.ipv4DnsPrimary = text;
                else if (info.ipv4DnsSecondary.empty()) info.ipv4DnsSecondary = text;
            } else if (address->sa_family == AF_INET6) {
                if (info.ipv6DnsPrimary.empty()) info.ipv6DnsPrimary = text;
                else if (info.ipv6DnsSecondary.empty()) info.ipv6DnsSecondary = text;
            }
        }
        adapters.push_back(std::move(info));
    }

    std::sort(adapters.begin(), adapters.end(),
              [](const AdapterInfo& left, const AdapterInfo& right) {
                  if (left.status == L"已连接" && right.status != L"已连接") return true;
                  if (left.status != L"已连接" && right.status == L"已连接") return false;
                  return left.name < right.name;
              });
    return adapters;
}

bool ValidateIPv4Config(const IPv4Config& config, std::wstring& error) {
    if (!IsValidAddress(AF_INET, config.address)) {
        error = L"IPv4 地址格式不正确。";
        return false;
    }
    if (!IsContiguousMask(config.mask)) {
        error = L"子网掩码格式不正确，或掩码不是连续掩码。";
        return false;
    }
    if (!config.gateway.empty() && !IsValidAddress(AF_INET, config.gateway)) {
        error = L"IPv4 默认网关格式不正确。";
        return false;
    }
    if (config.dnsPrimary.empty() && !config.dnsSecondary.empty()) {
        error = L"填写备用 DNS 时，必须同时填写首选 DNS。";
        return false;
    }
    if (!config.dnsPrimary.empty() &&
        !IsValidAddress(AF_INET, config.dnsPrimary)) {
        error = L"IPv4 首选 DNS 格式不正确。";
        return false;
    }
    if (!config.dnsSecondary.empty() &&
        !IsValidAddress(AF_INET, config.dnsSecondary)) {
        error = L"IPv4 备用 DNS 格式不正确。";
        return false;
    }
    return true;
}

bool ValidateIPv6Config(const IPv6Config& config, std::wstring& error) {
    if (!IsValidAddress(AF_INET6, config.address)) {
        error = L"IPv6 地址格式不正确。";
        return false;
    }
    if (config.prefixLength > 128) {
        error = L"IPv6 前缀长度必须在 0 到 128 之间。";
        return false;
    }
    if (!config.gateway.empty() && !IsValidAddress(AF_INET6, config.gateway)) {
        error = L"IPv6 默认网关格式不正确。";
        return false;
    }
    if (config.dnsPrimary.empty() && !config.dnsSecondary.empty()) {
        error = L"填写备用 DNS 时，必须同时填写首选 DNS。";
        return false;
    }
    if (!config.dnsPrimary.empty() &&
        !IsValidAddress(AF_INET6, config.dnsPrimary)) {
        error = L"IPv6 首选 DNS 格式不正确。";
        return false;
    }
    if (!config.dnsSecondary.empty() &&
        !IsValidAddress(AF_INET6, config.dnsSecondary)) {
        error = L"IPv6 备用 DNS 格式不正确。";
        return false;
    }
    return true;
}

ApplyResult ApplyIPv4Config(const AdapterInfo& adapter,
                            const IPv4Config& config) {
    std::wstringstream detail;
    const std::wstring index = std::to_wstring(adapter.ipv4Index);
    std::wstring addressArgs =
        L"interface ipv4 set address name=" + index +
        L" source=static address=" + Quote(config.address) +
        L" mask=" + Quote(config.mask);
    if (config.gateway.empty()) {
        addressArgs += L" gateway=none";
    } else {
        addressArgs += L" gateway=" + Quote(config.gateway) + L" gwmetric=1";
    }
    addressArgs += L" store=persistent";
    if (!RunStep(L"设置 IPv4 地址、掩码和网关", addressArgs, detail)) {
        return {false, L"IPv4 地址配置失败。", detail.str()};
    }

    if (config.dnsPrimary.empty()) {
        const std::wstring clearDnsArgs =
            L"interface ipv4 set dnsservers name=" + index +
            L" source=static address=none validate=no";
        if (!RunStep(L"清除 IPv4 DNS", clearDnsArgs, detail)) {
            return {false, L"IPv4 地址已修改，但清除 DNS 失败。",
                    detail.str()};
        }
    } else {
        const std::wstring primaryArgs =
            L"interface ipv4 set dnsservers name=" + index +
            L" source=static address=" + Quote(config.dnsPrimary) +
            L" register=primary validate=no";
        if (!RunStep(L"设置 IPv4 首选 DNS", primaryArgs, detail)) {
            return {false, L"IPv4 地址已修改，但 DNS 配置失败。",
                    detail.str()};
        }
    }

    if (!config.dnsPrimary.empty() && !config.dnsSecondary.empty()) {
        const std::wstring secondaryArgs =
            L"interface ipv4 add dnsservers name=" + index +
            L" address=" + Quote(config.dnsSecondary) +
            L" index=2 validate=no";
        if (!RunStep(L"设置 IPv4 备用 DNS", secondaryArgs, detail)) {
            return {false, L"IPv4 主配置已修改，但备用 DNS 配置失败。",
                    detail.str()};
        }
    }
    return {true, L"IPv4 配置已成功应用。", detail.str()};
}

ApplyResult ApplyIPv6Config(const AdapterInfo& adapter,
                            const IPv6Config& config) {
    std::wstringstream detail;
    const std::wstring index = std::to_wstring(adapter.ipv6Index);

    const std::wstring disableAuto =
        L"interface ipv6 set interface interface=" + index +
        L" routerdiscovery=disabled managedaddress=disabled "
        L"otherstateful=disabled store=persistent";
    if (!RunStep(L"关闭 IPv6 自动地址配置", disableAuto, detail)) {
        return {false, L"无法切换到静态 IPv6 配置。", detail.str()};
    }

    for (const auto& oldAddress : adapter.removableIpv6Addresses) {
        const std::wstring deleteActive =
            L"interface ipv6 delete address interface=" + index +
            L" address=" + Quote(oldAddress) + L" store=active";
        RunStep(L"从活动配置移除旧 IPv6 地址 " + oldAddress,
                deleteActive, detail);
        const std::wstring deletePersistent =
            L"interface ipv6 delete address interface=" + index +
            L" address=" + Quote(oldAddress) + L" store=persistent";
        RunStep(L"从持久配置移除旧 IPv6 地址 " + oldAddress,
                deletePersistent, detail);
    }

    const std::wstring addAddress =
        L"interface ipv6 add address interface=" + index +
        L" address=" + Quote(config.address + L"/" +
                              std::to_wstring(config.prefixLength)) +
        L" store=persistent";
    if (!RunStep(L"设置 IPv6 地址和前缀", addAddress, detail)) {
        return {false, L"IPv6 地址配置失败。", detail.str()};
    }

    const std::wstring deleteActiveRoute =
        L"interface ipv6 delete route prefix=::/0 interface=" + index +
        L" store=active";
    RunStep(L"清理活动 IPv6 默认路由", deleteActiveRoute, detail);
    const std::wstring deletePersistentRoute =
        L"interface ipv6 delete route prefix=::/0 interface=" + index +
        L" store=persistent";
    RunStep(L"清理持久 IPv6 默认路由", deletePersistentRoute, detail);
    if (!config.gateway.empty()) {
        const std::wstring addRoute =
            L"interface ipv6 add route prefix=::/0 interface=" + index +
            L" nexthop=" + Quote(config.gateway) +
            L" metric=1 store=persistent";
        if (!RunStep(L"设置 IPv6 默认网关", addRoute, detail)) {
            return {false, L"IPv6 地址已修改，但默认网关配置失败。",
                    detail.str()};
        }
    }

    if (config.dnsPrimary.empty()) {
        const std::wstring clearDnsArgs =
            L"interface ipv6 set dnsservers name=" + index +
            L" source=static address=none validate=no";
        if (!RunStep(L"清除 IPv6 DNS", clearDnsArgs, detail)) {
            return {false, L"IPv6 地址已修改，但清除 DNS 失败。",
                    detail.str()};
        }
    } else {
        const std::wstring primaryArgs =
            L"interface ipv6 set dnsservers name=" + index +
            L" source=static address=" + Quote(config.dnsPrimary) +
            L" register=primary validate=no";
        if (!RunStep(L"设置 IPv6 首选 DNS", primaryArgs, detail)) {
            return {false, L"IPv6 地址已修改，但 DNS 配置失败。",
                    detail.str()};
        }
    }
    if (!config.dnsPrimary.empty() && !config.dnsSecondary.empty()) {
        const std::wstring secondaryArgs =
            L"interface ipv6 add dnsservers name=" + index +
            L" address=" + Quote(config.dnsSecondary) +
            L" index=2 validate=no";
        if (!RunStep(L"设置 IPv6 备用 DNS", secondaryArgs, detail)) {
            return {false, L"IPv6 主配置已修改，但备用 DNS 配置失败。",
                    detail.str()};
        }
    }
    return {true, L"IPv6 配置已成功应用。", detail.str()};
}
