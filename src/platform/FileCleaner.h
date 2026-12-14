#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string_view>

namespace kf {

struct CleanStats {
    std::uint64_t bytesFreed = 0;
    std::uint32_t filesDeleted = 0;
    std::uint32_t filesSkipped = 0;

    CleanStats& operator+=(const CleanStats& other) noexcept;
};

struct CleanFilter {
    std::chrono::hours minimumAge{0};
    std::function<bool(std::wstring_view fileName)> accepts;
    std::function<bool()> shouldStop;
};

CleanStats DeleteContents(const std::filesystem::path& folder, const CleanFilter& filter = {});
CleanStats DeleteSingleFile(const std::filesystem::path& file);
bool RemoveTree(const std::filesystem::path& folder);
[[nodiscard]] std::uint64_t FolderSize(const std::filesystem::path& folder);

}
