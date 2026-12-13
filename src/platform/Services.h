#pragma once

#include <chrono>
#include <vector>
#include <initializer_list>
#include <string_view>

namespace kf::services {

inline constexpr std::chrono::milliseconds kDefaultTimeout = std::chrono::seconds(45);

class PauseGroup {
public:
    PauseGroup() = default;
    PauseGroup(const PauseGroup&) = delete;
    PauseGroup& operator=(const PauseGroup&) = delete;
    ~PauseGroup() { Resume(); }
    bool Pause(std::wstring_view service);
    bool Resume();
private:
    std::vector<std::wstring_view> active_;
};

bool Stop(std::wstring_view name, std::chrono::milliseconds timeout = kDefaultTimeout);
bool Start(std::wstring_view name, std::chrono::milliseconds timeout = kDefaultTimeout);

}
