#pragma once

#include <winsock2.h>
#include <windows.h>
#include <string>
#include <vector>

struct AdapterInfo {
    ULONG ipv4Index = 0;
    ULONG ipv6Index = 0;
    std::wstring name;
    std::wstring description;
    std::wstring status;
    bool enabled = false;

    std::wstring ipv4Address;
    std::wstring ipv4Mask;
    std::wstring ipv4Gateway;
    std::wstring ipv4DnsPrimary;
    std::wstring ipv4DnsSecondary;

    std::wstring ipv6Address;
    std::wstring ipv6Prefix;
    std::wstring ipv6Gateway;
    std::wstring ipv6DnsPrimary;
    std::wstring ipv6DnsSecondary;
    std::vector<std::wstring> removableIpv6Addresses;
};

struct IPv4Config {
    std::wstring address;
    std::wstring mask;
    std::wstring gateway;
    std::wstring dnsPrimary;
    std::wstring dnsSecondary;
};

struct IPv6Config {
    std::wstring address;
    unsigned prefixLength = 64;
    std::wstring gateway;
    std::wstring dnsPrimary;
    std::wstring dnsSecondary;
};

struct ApplyResult {
    bool success = false;
    std::wstring message;
    std::wstring detail;
};

bool IsRunningAsAdministrator();
std::vector<AdapterInfo> EnumeratePhysicalAdapters(std::wstring& error);
bool ValidateIPv4Config(const IPv4Config& config, std::wstring& error);
bool ValidateIPv6Config(const IPv6Config& config, std::wstring& error);
ApplyResult ApplyIPv4Config(const AdapterInfo& adapter, const IPv4Config& config);
ApplyResult ApplyIPv6Config(const AdapterInfo& adapter, const IPv6Config& config);
