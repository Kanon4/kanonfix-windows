#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace kf::paths {

[[nodiscard]] std::filesystem::path SystemDirectory();
[[nodiscard]] std::filesystem::path WindowsDirectory();
[[nodiscard]] std::filesystem::path TempDirectory();
[[nodiscard]] std::filesystem::path LocalAppData();
[[nodiscard]] std::filesystem::path ProgramData();
[[nodiscard]] std::filesystem::path ProgramFiles();
[[nodiscard]] std::filesystem::path Desktop();
[[nodiscard]] std::filesystem::path Downloads();

[[nodiscard]] std::wstring SystemDrive();
[[nodiscard]] std::wstring Quoted(const std::filesystem::path& path);
[[nodiscard]] std::wstring SystemTool(std::wstring_view executable);
[[nodiscard]] bool Exists(const std::filesystem::path& path);

}
