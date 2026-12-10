#pragma once

#include <chrono>
#include <string_view>

namespace kf::services {

inline constexpr std::chrono::milliseconds kDefaultTimeout = std::chrono::seconds(45);

bool Stop(std::wstring_view name, std::chrono::milliseconds timeout = kDefaultTimeout);
bool Start(std::wstring_view name, std::chrono::milliseconds timeout = kDefaultTimeout);

}
