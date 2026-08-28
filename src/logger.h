#pragma once

#include "network.h"

#include <string>

void InitializeLogger();
void LogApplicationEvent(const std::wstring& event, const std::wstring& detail);
void LogIPv4Apply(const AdapterInfo& adapter, const IPv4Config& config,
                  const ApplyResult& result);
void LogIPv6Apply(const AdapterInfo& adapter, const IPv6Config& config,
                  const ApplyResult& result);

