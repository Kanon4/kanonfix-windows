#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kf {

struct EventEntry {
    std::wstring provider;
    std::uint32_t id = 0;
    std::wstring time;
    std::wstring message;
    std::wstring firstValue;
    std::wstring updateId;
    std::uint64_t timestamp = 0;
};

[[nodiscard]] std::vector<EventEntry> QueryEvents(const std::wstring& channel, const std::wstring& xpath, std::size_t maximum);

}
