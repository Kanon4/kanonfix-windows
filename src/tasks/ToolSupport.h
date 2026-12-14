#pragma once

#include "core/Task.h"
#include "platform/ComponentStore.h"
#include "platform/Process.h"

#include <cstdint>
#include <array>
#include <filesystem>
#include <string>
#include <string_view>

namespace kf::tasks {

ProcessResult RunTool(TaskContext& context, std::wstring commandLine, std::string standardInput = {}, bool finishOnCancel = false);

struct KernelDump {
    DWORD code{};
    std::array<std::uint64_t, 4> parameters{};
};
bool ReadKernelDump(HANDLE file, KernelDump& dump);
bool MoveAside(const std::filesystem::path& folder);

enum class SfcVerdict { Clean, Repaired, Unrepaired, ViolationsFound, RepairPending, Failed, Unknown };

SfcVerdict SfcResult(const std::filesystem::path& log, std::uint64_t start, std::wstring_view output);

struct SfcRun {
    ProcessResult process;
    SfcVerdict verdict = SfcVerdict::Unknown;
};

[[nodiscard]] SfcRun RunSystemFileChecker(TaskContext& context, std::wstring_view argument);
[[nodiscard]] std::filesystem::path ComponentLogPath();

[[nodiscard]] ProgressHandler ReportTo(TaskContext& context);
[[nodiscard]] std::string FreedSummary(std::uint64_t bytes);

}
