#include "platform/Text.h"

#include <Windows.h>

#include <algorithm>
#include <cwctype>
#include <format>
#include <iterator>

namespace kf::text {

namespace {

bool EqualInsensitive(wchar_t left, wchar_t right)
{
    return std::towlower(left) == std::towlower(right);
}

}

std::wstring Widen(std::string_view utf8)
{
    if (utf8.empty()) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), result.data(), length);
    return result;
}

std::string Narrow(std::wstring_view wide)
{
    if (wide.empty()) {
        return {};
    }
    const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), result.data(), length, nullptr, nullptr);
    return result;
}

std::string FormatBytes(std::uint64_t bytes)
{
    constexpr const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < std::size(units)) {
        value /= 1024.0;
        ++unit;
    }
    return unit == 0 ? std::format("{}B", bytes) : std::format("{:.1f}{}", value, units[unit]);
}

std::optional<int> LastPercent(std::wstring_view line)
{
    const size_t sign = line.rfind(L'%');
    if (sign == std::wstring_view::npos) {
        return std::nullopt;
    }

    size_t start = sign;
    while (start > 0 && (std::iswdigit(line[start - 1]) || line[start - 1] == L'.' || line[start - 1] == L',')) {
        --start;
    }

    std::wstring_view number = line.substr(start, sign - start);
    number = number.substr(0, number.find_first_of(L".,"));
    if (number.empty() || number.size() > 3) {
        return std::nullopt;
    }

    int value = 0;
    for (const wchar_t digit : number) {
        value = value * 10 + (digit - L'0');
    }
    return value <= 100 ? std::optional<int>(value) : std::nullopt;
}

bool ContainsInsensitive(std::wstring_view haystack, std::wstring_view needle)
{
    return std::ranges::search(haystack, needle, EqualInsensitive).begin() != haystack.end() || needle.empty();
}

bool StartsWithInsensitive(std::wstring_view text, std::wstring_view prefix)
{
    return text.size() >= prefix.size() && std::ranges::equal(text.substr(0, prefix.size()), prefix, EqualInsensitive);
}

bool EndsWithInsensitive(std::wstring_view text, std::wstring_view suffix)
{
    return text.size() >= suffix.size() && std::ranges::equal(text.substr(text.size() - suffix.size()), suffix, EqualInsensitive);
}

}
