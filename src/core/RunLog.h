#pragma once

#include <filesystem>
#include "core/Task.h"
#include <span>
#include <fstream>
#include <mutex>
#include <string_view>

namespace kf {

struct RunSnapshot;
bool WriteReports(const std::filesystem::path& log, const RunSnapshot& run, std::span<const TaskDefinition> catalog);

class RunLog {
public:
    RunLog();

    void Write(std::wstring_view line);
    bool Flush();
    [[nodiscard]] const std::filesystem::path& Path() const noexcept { return path_; }

private:
    std::mutex mutex_;
    std::filesystem::path path_;
    std::ofstream file_;
};

}
