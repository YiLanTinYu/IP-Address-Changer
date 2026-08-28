#include "network.h"

#include <iostream>
#include <string>

namespace {

int failures = 0;

void Expect(bool condition, const char* name) {
    if (!condition) {
        std::cerr << "FAILED: " << name << '\n';
        ++failures;
    }
}

}  // namespace

int main() {
    std::wstring error;

    IPv4Config valid4{
        L"192.168.10.20", L"255.255.255.0", L"192.168.10.1",
        L"223.5.5.5", L"1.1.1.1"};
    Expect(ValidateIPv4Config(valid4, error), "valid IPv4");

    IPv4Config badAddress = valid4;
    badAddress.address = L"192.168.1.999";
    Expect(!ValidateIPv4Config(badAddress, error), "reject invalid IPv4");

    IPv4Config badMask = valid4;
    badMask.mask = L"255.0.255.0";
    Expect(!ValidateIPv4Config(badMask, error), "reject non-contiguous mask");

    IPv4Config optional4 = valid4;
    optional4.gateway.clear();
    optional4.dnsSecondary.clear();
    Expect(ValidateIPv4Config(optional4, error), "optional IPv4 fields");

    IPv4Config noDns4 = valid4;
    noDns4.gateway.clear();
    noDns4.dnsPrimary.clear();
    noDns4.dnsSecondary.clear();
    Expect(ValidateIPv4Config(noDns4, error), "IPv4 without gateway and DNS");

    IPv4Config secondaryOnly4 = valid4;
    secondaryOnly4.dnsPrimary.clear();
    Expect(!ValidateIPv4Config(secondaryOnly4, error),
           "reject IPv4 secondary DNS without primary");

    IPv6Config valid6{
        L"2001:db8::100", 64, L"2001:db8::1",
        L"2400:3200::1", L"2400:3200:baba::1"};
    Expect(ValidateIPv6Config(valid6, error), "valid IPv6");

    IPv6Config bad6 = valid6;
    bad6.address = L"2001:::100";
    Expect(!ValidateIPv6Config(bad6, error), "reject invalid IPv6");

    IPv6Config badPrefix = valid6;
    badPrefix.prefixLength = 129;
    Expect(!ValidateIPv6Config(badPrefix, error), "reject invalid prefix");

    IPv6Config optional6 = valid6;
    optional6.gateway.clear();
    optional6.dnsSecondary.clear();
    Expect(ValidateIPv6Config(optional6, error), "optional IPv6 fields");

    IPv6Config noDns6 = valid6;
    noDns6.gateway.clear();
    noDns6.dnsPrimary.clear();
    noDns6.dnsSecondary.clear();
    Expect(ValidateIPv6Config(noDns6, error), "IPv6 without gateway and DNS");

    IPv6Config secondaryOnly6 = valid6;
    secondaryOnly6.dnsPrimary.clear();
    Expect(!ValidateIPv6Config(secondaryOnly6, error),
           "reject IPv6 secondary DNS without primary");

    if (failures == 0) {
        std::cout << "All validation tests passed.\n";
    }
    return failures == 0 ? 0 : 1;
}
