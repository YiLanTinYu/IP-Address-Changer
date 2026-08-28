#include "logger.h"
#include "app_version.h"
#include "settings.h"

#include <windows.h>

#include <sstream>
#include <vector>

namespace {

constexpr ULONGLONG kMaxLogBytes = 5ULL * 1024ULL * 1024ULL;
constexpr int kMaxLogFiles = 10;

std::wstring LogDirectory() {
    return GetExecutableDirectory() + L"\\logs";
}

std::wstring LogPath(int index = 0) {
    if (index == 0) return LogDirectory() + L"\\ip_changer.log";
    return LogDirectory() + L"\\ip_changer." + std::to_wstring(index) + L".log";
}

void RotateIfNeeded() {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(LogPath().c_str(), GetFileExInfoStandard, &data)) return;
    ULARGE_INTEGER size{};
    size.HighPart = data.nFileSizeHigh;
    size.LowPart = data.nFileSizeLow;
    if (size.QuadPart < kMaxLogBytes) return;
    DeleteFileW(LogPath(kMaxLogFiles).c_str());
    for (int index = kMaxLogFiles - 1; index >= 1; --index) {
        MoveFileExW(LogPath(index).c_str(), LogPath(index + 1).c_str(),
                    MOVEFILE_REPLACE_EXISTING);
    }
    MoveFileExW(LogPath().c_str(), LogPath(1).c_str(), MOVEFILE_REPLACE_EXISTING);
}

std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(),
        static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string output(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        output.data(), size, nullptr, nullptr);
    return output;
}

std::wstring Timestamp() {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t buffer[64] = {};
    swprintf_s(buffer, L"%04u-%02u-%02u %02u:%02u:%02u",
               time.wYear, time.wMonth, time.wDay,
               time.wHour, time.wMinute, time.wSecond);
    return buffer;
}

void WriteLine(const std::wstring& message) {
    CreateDirectoryW(LogDirectory().c_str(), nullptr);
    RotateIfNeeded();
    const std::string utf8 = ToUtf8(L"[" + Timestamp() + L"] " + message + L"\r\n");
    HANDLE file = CreateFileW(LogPath().c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart == 0) {
        const unsigned char bom[] = {0xEF, 0xBB, 0xBF};
        DWORD written = 0;
        WriteFile(file, bom, sizeof(bom), &written, nullptr);
    }
    DWORD written = 0;
    WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    CloseHandle(file);
}

std::wstring ResultText(const ApplyResult& result) {
    return result.success ? L"成功" : L"失败";
}

}  // namespace

void InitializeLogger() {
    CreateDirectoryW(LogDirectory().c_str(), nullptr);
    const wchar_t* architecture =
#ifdef _WIN64
        L"x64";
#else
        L"x86";
#endif
    WriteLine(L"程序启动 | 产品=IP地址修改器"
              L" | 版本=" IP_CHANGER_VERSION_WSTRING
              L" | 作者=" IP_CHANGER_AUTHOR_WSTRING
              L" | 架构=" + std::wstring(architecture) +
              L" | 管理员权限=" +
              std::wstring(IsRunningAsAdministrator() ? L"是" : L"否"));
}

void LogApplicationEvent(const std::wstring& event, const std::wstring& detail) {
    WriteLine(event + (detail.empty() ? L"" : L" | " + detail));
}

void LogIPv4Apply(const AdapterInfo& adapter, const IPv4Config& config,
                  const ApplyResult& result) {
    std::wstringstream line;
    line << L"应用 IPv4 | 网卡=" << adapter.name
         << L" | 索引=" << adapter.ipv4Index
         << L" | IP=" << config.address
         << L" | 掩码=" << config.mask
         << L" | 网关=" << config.gateway
         << L" | 首选DNS=" << config.dnsPrimary
         << L" | 备用DNS=" << config.dnsSecondary
         << L" | 结果=" << ResultText(result)
         << L" | " << result.message;
    WriteLine(line.str());
    if (!result.detail.empty()) WriteLine(L"IPv4 执行明细 | " + result.detail);
}

void LogIPv6Apply(const AdapterInfo& adapter, const IPv6Config& config,
                  const ApplyResult& result) {
    std::wstringstream line;
    line << L"应用 IPv6 | 网卡=" << adapter.name
         << L" | 索引=" << adapter.ipv6Index
         << L" | IP=" << config.address
         << L" | 前缀=" << config.prefixLength
         << L" | 网关=" << config.gateway
         << L" | 首选DNS=" << config.dnsPrimary
         << L" | 备用DNS=" << config.dnsSecondary
         << L" | 结果=" << ResultText(result)
         << L" | " << result.message;
    WriteLine(line.str());
    if (!result.detail.empty()) WriteLine(L"IPv6 执行明细 | " + result.detail);
}
