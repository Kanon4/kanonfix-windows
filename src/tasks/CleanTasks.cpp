#include "tasks/Tasks.h"

#include "platform/FileCleaner.h"
#include "platform/Paths.h"
#include "platform/Services.h"
#include "platform/Text.h"
#include "platform/UserSession.h"
#include "tasks/ToolSupport.h"

#include <Windows.h>
#include <shellapi.h>

#include <chrono>
#include <filesystem>
#include <format>

namespace kf::tasks {

namespace {

constexpr std::chrono::hours kOneDay{24};
constexpr std::chrono::hours kThirtyDays{24 * 30};

CleanFilter OlderThan(std::chrono::hours age)
{
    CleanFilter filter;
    filter.minimumAge = age;
    return filter;
}

TaskOutcome ReportCleaning(TaskContext& context, const CleanStats& stats)
{
    context.Finding(std::format(L"{} FILES / {} SKIPPED / {}", stats.filesDeleted, stats.filesSkipped, text::Widen(text::FormatBytes(stats.bytesFreed))));
    if (stats.filesSkipped) return TaskOutcome::Warning(std::format("{} SKIPPED", stats.filesSkipped));
    return TaskOutcome::Ok(FreedSummary(stats.bytesFreed));
}

std::filesystem::path DeliveryOptimizationCache()
{
    return paths::WindowsDirectory() / L"ServiceProfiles" / L"NetworkService" / L"AppData" / L"Local" / L"Microsoft" /
           L"Windows" / L"DeliveryOptimization" / L"Cache";
}

}

TaskOutcome CleanUserTemp(TaskContext& context)
{
    context.SetDetail("CLEANING");
    const UserImpersonation user;
    if (!user.IsActive()) {
        context.Log(L"Could not take the signed-in user's rights, so their temp folder was left alone");
        return TaskOutcome::Skipped("NO USER");
    }
    const auto local = paths::LocalAppData();
    const auto temp = (local / L"Temp").lexically_normal();
    if (!local.is_absolute() || local == local.root_path()) return TaskOutcome::Skipped("NO USER TEMP");
    return ReportCleaning(context, DeleteContents(temp, OlderThan(kOneDay)));
}

TaskOutcome CleanWindowsTemp(TaskContext& context)
{
    context.SetDetail("CLEANING");
    return ReportCleaning(context, DeleteContents(paths::WindowsDirectory() / L"Temp", OlderThan(kOneDay)));
}

TaskOutcome CleanUpdateCache(TaskContext& context)
{
    context.SetDetail("STOPPING UPDATE");
    services::PauseGroup paused;
    if (!paused.Pause(L"wuauserv") || !paused.Pause(L"bits")) return TaskOutcome::Failed("SERVICE BUSY");
    context.SetProgress(30);

    context.SetDetail("CLEANING");
    const CleanStats stats = DeleteContents(paths::WindowsDirectory() / L"SoftwareDistribution" / L"Download");
    context.SetProgress(80);

    context.SetDetail("STARTING UPDATE");
    if (!paused.Resume()) return TaskOutcome::Failed("SERVICE ERROR");
    return ReportCleaning(context, stats);
}

TaskOutcome CleanComponentStore(TaskContext& context)
{
    context.SetDetail("DISM CLEANUP");
    const ProcessResult result =
        RunTool(context, paths::SystemTool(L"dism.exe") + L" /Online /Cleanup-Image /StartComponentCleanup");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    return result.exitCode == 0 ? TaskOutcome::Ok("CLEANED") : TaskOutcome::Failed("DISM ERROR");
}

TaskOutcome EmptyRecycleBin(TaskContext& context)
{
    SHQUERYRBINFO info{};
    info.cbSize = sizeof(info);
    if (SUCCEEDED(SHQueryRecycleBinW(nullptr, &info)) && info.i64NumItems == 0) {
        return TaskOutcome::Ok("ALREADY EMPTY");
    }

    context.SetDetail("EMPTYING");
    const HRESULT result = SHEmptyRecycleBinW(nullptr, nullptr, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND);
    if (FAILED(result)) {
        context.Log(std::format(L"SHEmptyRecycleBin failed: 0x{:08X}", static_cast<unsigned long>(result)));
        return TaskOutcome::Failed("EMPTY FAILED");
    }
    return TaskOutcome::Ok(FreedSummary(static_cast<std::uint64_t>(info.i64Size)));
}

TaskOutcome CleanCrashReports(TaskContext& context)
{
    context.SetDetail("CLEANING");
    const std::filesystem::path windows = paths::WindowsDirectory();
    const std::filesystem::path sharedReports = paths::ProgramData() / L"Microsoft" / L"Windows" / L"WER";

    CleanStats stats;
    for (const auto& folder : {sharedReports / L"ReportArchive", sharedReports / L"ReportQueue", sharedReports / L"Temp",
                               windows / L"LiveKernelReports"}) {
        stats += DeleteContents(folder, OlderThan(kThirtyDays));
    }
    if (const UserImpersonation user; user.IsActive()) {
        const std::filesystem::path local = paths::LocalAppData();
        const std::filesystem::path userReports = local / L"Microsoft" / L"Windows" / L"WER";
        for (const auto& folder : {userReports / L"ReportArchive", userReports / L"ReportQueue", local / L"CrashDumps"}) {
            stats += DeleteContents(folder, OlderThan(kThirtyDays));
        }
    }
    context.SetProgress(60);

    CleanFilter oldDumps = OlderThan(kThirtyDays);
    oldDumps.accepts = [](std::wstring_view name) { return text::EndsWithInsensitive(name, L".dmp"); };
    stats += DeleteContents(windows / L"Minidump", oldDumps);
    return ReportCleaning(context, stats);
}

TaskOutcome CleanDeliveryOptimization(TaskContext& context)
{
    const std::filesystem::path cache = DeliveryOptimizationCache();
    const std::uint64_t before = FolderSize(cache);

    context.SetDetail("CLEANING");
    const std::wstring powershell =
        paths::Quoted(paths::SystemDirectory() / L"WindowsPowerShell" / L"v1.0" / L"powershell.exe");
    const ProcessResult result = RunTool(
        context, powershell + L" -NoProfile -NonInteractive -Command \"Import-Module (Join-Path $PSHOME 'Modules\\DeliveryOptimization\\DeliveryOptimization.psd1') -ErrorAction Stop; DeliveryOptimization\\Delete-DeliveryOptimizationCache -Force -ErrorAction Stop\"");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    if (result.exitCode != 0) {
        return TaskOutcome::Failed("DO ERROR");
    }

    const std::uint64_t after = FolderSize(cache);
    return TaskOutcome::Ok(FreedSummary(before > after ? before - after : 0));
}

}
