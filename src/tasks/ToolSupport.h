#pragma once

#include "core/Task.h"
#include "platform/ComponentStore.h"
#include "platform/Process.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace kf::tasks {

ProcessResult RunTool(TaskContext& context, std::wstring commandLine, std::string standardInput = {}, bool finishOnCancel = false);

enum class SfcVerdict { Clean, Repaired, Unrepaired, ViolationsFound, RepairPending, Failed, Unknown };

struct SfcRun {
    ProcessResult process;
    SfcVerdict verdict = SfcVerdict::Unknown;
};

[[nodiscard]] SfcRun RunSystemFileChecker(TaskContext& context, std::wstring_view argument);
[[nodiscard]] std::filesystem::path ComponentLogPath();

[[nodiscard]] ProgressHandler ReportTo(TaskContext& context);
[[nodiscard]] std::string FreedSummary(std::uint64_t bytes);

}
