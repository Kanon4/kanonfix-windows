#pragma once

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>

namespace kf {

class RunLog {
public:
    RunLog();

    void Write(std::wstring_view line);
    [[nodiscard]] const std::filesystem::path& Path() const noexcept { return path_; }

private:
    std::mutex mutex_;
    std::filesystem::path path_;
    std::ofstream file_;
};

}
