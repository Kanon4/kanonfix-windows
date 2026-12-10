#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace kf::text {

[[nodiscard]] std::wstring Widen(std::string_view utf8);
[[nodiscard]] std::string Narrow(std::wstring_view wide);

[[nodiscard]] std::string FormatBytes(std::uint64_t bytes);
[[nodiscard]] std::optional<int> LastPercent(std::wstring_view line);
[[nodiscard]] bool ContainsInsensitive(std::wstring_view haystack, std::wstring_view needle);
[[nodiscard]] bool StartsWithInsensitive(std::wstring_view text, std::wstring_view prefix);
[[nodiscard]] bool EndsWithInsensitive(std::wstring_view text, std::wstring_view suffix);

}
