#include "settings.h"

#include <windows.h>
#include <shlwapi.h>

#include <algorithm>
#include <cwctype>

namespace {

std::wstring SettingsPath() {
    return GetExecutableDirectory() + L"\\profiles.ini";
}

std::wstring ReadValue(const std::wstring& section, const wchar_t* key) {
    std::vector<wchar_t> buffer(4096);
    GetPrivateProfileStringW(section.c_str(), key, L"", buffer.data(),
                             static_cast<DWORD>(buffer.size()),
                             SettingsPath().c_str());
    return buffer.data();
}

bool WriteValue(const std::wstring& section, const wchar_t* key,
                const std::wstring& value) {
    return WritePrivateProfileStringW(section.c_str(), key, value.c_str(),
                                      SettingsPath().c_str()) != FALSE;
}

std::wstring SectionName(int index) {
    return L"Profile" + std::to_wstring(index);
}

std::vector<SavedProfile> LoadInternal() {
    std::vector<SavedProfile> profiles;
    for (int index = 1; index <= 100; ++index) {
        const std::wstring section = SectionName(index);
        SavedProfile profile;
        profile.name = ReadValue(section, L"Name");
        if (profile.name.empty()) continue;
        profile.ipv4Mask = ReadValue(section, L"IPv4Mask");
        profile.ipv4Gateway = ReadValue(section, L"IPv4Gateway");
        profile.ipv4DnsPrimary = ReadValue(section, L"IPv4DnsPrimary");
        profile.ipv4DnsSecondary = ReadValue(section, L"IPv4DnsSecondary");
        profile.ipv6Prefix = ReadValue(section, L"IPv6Prefix");
        profile.ipv6Gateway = ReadValue(section, L"IPv6Gateway");
        profile.ipv6DnsPrimary = ReadValue(section, L"IPv6DnsPrimary");
        profile.ipv6DnsSecondary = ReadValue(section, L"IPv6DnsSecondary");
        profiles.push_back(std::move(profile));
    }
    return profiles;
}

bool RewriteAll(const std::vector<SavedProfile>& profiles, std::wstring& error) {
    const std::wstring path = SettingsPath();
    for (int index = 1; index <= 100; ++index) {
        WritePrivateProfileStringW(SectionName(index).c_str(), nullptr, nullptr,
                                   path.c_str());
    }
    for (size_t i = 0; i < profiles.size(); ++i) {
        const std::wstring section = SectionName(static_cast<int>(i + 1));
        const SavedProfile& profile = profiles[i];
        const bool success =
            WriteValue(section, L"Name", profile.name) &&
            WriteValue(section, L"IPv4Mask", profile.ipv4Mask) &&
            WriteValue(section, L"IPv4Gateway", profile.ipv4Gateway) &&
            WriteValue(section, L"IPv4DnsPrimary", profile.ipv4DnsPrimary) &&
            WriteValue(section, L"IPv4DnsSecondary", profile.ipv4DnsSecondary) &&
            WriteValue(section, L"IPv6Prefix", profile.ipv6Prefix) &&
            WriteValue(section, L"IPv6Gateway", profile.ipv6Gateway) &&
            WriteValue(section, L"IPv6DnsPrimary", profile.ipv6DnsPrimary) &&
            WriteValue(section, L"IPv6DnsSecondary", profile.ipv6DnsSecondary);
        if (!success) {
            error = L"无法写入 profiles.ini。请确认程序目录具有写入权限。";
            return false;
        }
    }
    return true;
}

}  // namespace

std::wstring GetExecutableDirectory() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    return path;
}

std::vector<SavedProfile> LoadProfiles() {
    return LoadInternal();
}

bool SaveProfile(const SavedProfile& profile, std::wstring& error) {
    error.clear();
    if (profile.name.empty()) {
        error = L"配置方案名称不能为空。";
        return false;
    }
    std::vector<SavedProfile> profiles = LoadInternal();
    const auto found = std::find_if(
        profiles.begin(), profiles.end(), [&](const SavedProfile& item) {
            return _wcsicmp(item.name.c_str(), profile.name.c_str()) == 0;
        });
    if (found != profiles.end()) *found = profile;
    else profiles.push_back(profile);
    return RewriteAll(profiles, error);
}

bool DeleteProfile(const std::wstring& name, std::wstring& error) {
    error.clear();
    std::vector<SavedProfile> profiles = LoadInternal();
    const size_t before = profiles.size();
    profiles.erase(std::remove_if(
        profiles.begin(), profiles.end(), [&](const SavedProfile& item) {
            return _wcsicmp(item.name.c_str(), name.c_str()) == 0;
        }), profiles.end());
    if (profiles.size() == before) {
        error = L"未找到要删除的配置方案。";
        return false;
    }
    return RewriteAll(profiles, error);
}

