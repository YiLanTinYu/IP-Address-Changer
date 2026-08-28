#pragma once

#include <string>
#include <vector>

struct SavedProfile {
    std::wstring name;
    std::wstring ipv4Mask;
    std::wstring ipv4Gateway;
    std::wstring ipv4DnsPrimary;
    std::wstring ipv4DnsSecondary;
    std::wstring ipv6Prefix;
    std::wstring ipv6Gateway;
    std::wstring ipv6DnsPrimary;
    std::wstring ipv6DnsSecondary;
};

std::wstring GetExecutableDirectory();
std::vector<SavedProfile> LoadProfiles();
bool SaveProfile(const SavedProfile& profile, std::wstring& error);
bool DeleteProfile(const std::wstring& name, std::wstring& error);

