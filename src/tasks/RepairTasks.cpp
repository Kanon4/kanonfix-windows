#include "tasks/Tasks.h"
#include "tasks/Servicing.h"

#include "platform/ComponentStore.h"
#include "platform/FileCleaner.h"
#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/Services.h"
#include "platform/Text.h"
#include "platform/UserSession.h"
#include "tasks/ToolSupport.h"

#include <Windows.h>
#include <SRRestorePtAPI.h>
#include <winioctl.h>
#include <TlHelp32.h>

#include <algorithm>
#include <chrono>
#include <cwchar>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace kf::tasks {

namespace {

constexpr wchar_t kCurrentVersionKey[] = LR"(SOFTWARE\Microsoft\Windows NT\CurrentVersion)";
constexpr std::wstring_view kUpdateServices[] = {L"wuauserv", L"bits", L"cryptsvc"};

std::wstring ReadRegistryText(const wchar_t* subKey, const wchar_t* value, DWORD type)
{
    DWORD size = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, subKey, value, type, nullptr, nullptr, &size) != ERROR_SUCCESS || size == 0) {
        return {};
    }
    std::wstring text(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_LOCAL_MACHINE, subKey, value, type, nullptr, text.data(), &size) != ERROR_SUCCESS) {
        return {};
    }
    while (!text.empty() && text.back() == L'\0') {
        text.pop_back();
    }
    std::ranges::replace(text, L'\0', L' ');
    return text;
}

struct InstallImage {
    std::wstring path;
    unsigned index = 0;
    bool compressed = false;
};

std::optional<InstallImage> FindInstallImage(const std::wstring& edition)
{
    const DWORD drives = GetLogicalDrives();
    for (int letter = 0; letter < 26; ++letter) {
        if ((drives & (1u << letter)) == 0) {
            continue;
        }
        const std::wstring root = std::wstring(1, static_cast<wchar_t>(L'A' + letter)) + L":\\";
        if (GetDriveTypeW(root.c_str()) != DRIVE_CDROM) continue;
        const std::wstring sources = std::wstring(1, static_cast<wchar_t>(L'A' + letter)) + LR"(:\sources\)";
        for (const auto& [file, compressed] : {std::pair{L"install.wim", false}, std::pair{L"install.esd", true}}) {
            const std::wstring path = sources + file;
            if (!paths::Exists(path)) {
                continue;
            }
            if (const auto index = ComponentStore::FindImageIndex(path, edition)) {
                return InstallImage{path, *index, compressed};
            }
        }
    }
    return std::nullopt;
}

bool ExportRepairDetails(const std::filesystem::path& destination)
{
    const UniqueHandle source(CreateFileW(ComponentLogPath().c_str(), GENERIC_READ,
                                          FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                          FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!source) {
        return false;
    }

    const UserImpersonation user;
    if (!user.IsActive()) {
        return false;
    }
    std::ofstream output(destination, std::ios::binary);
    std::string pending;
    std::string buffer(64 * 1024, '\0');
    DWORD read = 0;
    while (ReadFile(source.Get(), buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) && read > 0) {
        if (pending.size() > 1024 * 1024) return false;
        pending.append(buffer.data(), read);
        size_t start = 0;
        for (size_t end = pending.find('\n'); end != std::string::npos; end = pending.find('\n', start)) {
            const std::string_view line(pending.data() + start, end - start + 1);
            if (line.find("[SR]") != std::string_view::npos) {
                output << line;
            }
            start = end + 1;
        }
        pending.erase(0, start);
    }
    if (pending.find("[SR]") != std::string::npos) {
        output << pending << '\n';
    }
    return output.good();
}

std::size_t CloseExplorer()
{
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);

    const UniqueHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snapshot) {
        return 0;
    }

    std::size_t closed = 0;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot.Get(), &entry); more; more = Process32NextW(snapshot.Get(), &entry)) {
        DWORD processSession = 0;
        if (_wcsicmp(entry.szExeFile, L"explorer.exe") != 0 || !ProcessIdToSessionId(entry.th32ProcessID, &processSession) ||
            processSession != session) {
            continue;
        }
        const UniqueHandle process(OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, entry.th32ProcessID));
        if (process && TerminateProcess(process.Get(), 1)) {
            WaitForSingleObject(process.Get(), 5000);
            ++closed;
        }
    }
    return closed;
}

CleanStats DeleteIconCaches()
{
    const UserImpersonation user;
    if (!user.IsActive()) {
        return {};
    }
    const std::filesystem::path local = paths::LocalAppData();
    CleanStats stats = DeleteSingleFile(local / L"IconCache.db");
    CleanFilter caches;
    caches.accepts = [](std::wstring_view name) {
        return text::EndsWithInsensitive(name, L".db") &&
               (text::StartsWithInsensitive(name, L"iconcache_") || text::StartsWithInsensitive(name, L"thumbcache_"));
    };
    stats += DeleteContents(local / L"Microsoft" / L"Windows" / L"Explorer", caches);
    return stats;
}

bool WaitForShell(std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!GetShellWindow()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return true;
}

bool LaunchExplorer(HANDLE userToken)
{
    const std::wstring explorer = (paths::WindowsDirectory() / L"explorer.exe").wstring();
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};

    // Never start the shell elevated: it would load the user's shell extensions with administrator rights.
    const BOOL launched =
        userToken && CreateProcessWithTokenW(userToken, 0, explorer.c_str(), nullptr, 0, nullptr, nullptr, &startup, &info);
    if (launched) {
        CloseHandle(info.hThread);
        CloseHandle(info.hProcess);
    }
    return launched != FALSE;
}

}

TaskOutcome CreateRestorePoint(TaskContext& context)
{
    context.SetDetail("CREATING POINT");
    RESTOREPOINTINFOW point{};
    point.dwEventType = BEGIN_SYSTEM_CHANGE;
    point.dwRestorePtType = MODIFY_SETTINGS;
    wcscpy_s(point.szDescription, L"KanonFix before repairs");

    STATEMGRSTATUS status{};
    if (!SRSetRestorePointW(&point, &status) || status.nStatus != ERROR_SUCCESS || status.llSequenceNumber <= 0) {
        context.Log(std::format(L"System Restore returned status {}", status.nStatus));
        if (status.nStatus == ERROR_SERVICE_DISABLED) {
            context.Log(L"Turn on System Protection: System Properties, System Protection, Configure.");
            return TaskOutcome::Failed("PROTECTION OFF");
        }
        return TaskOutcome::Failed("RESTORE ERROR");
    }

    point.dwEventType = END_SYSTEM_CHANGE;
    point.llSequenceNumber = status.llSequenceNumber;
    if (!SRSetRestorePointW(&point, &status) || status.nStatus != ERROR_SUCCESS) {
        return TaskOutcome::Failed("RESTORE ERROR");
    }
    context.Log(L"Windows creates at most one restore point per 24 hours, so a recent one may be reused.");
    return TaskOutcome::Ok("POINT READY");
}

static TaskOutcome RepairFromMedia(TaskContext& context)
{
    context.SetDetail("LOOKING FOR ISO");
    const auto image = FindInstallImage(ReadRegistryText(kCurrentVersionKey, L"EditionID", RRF_RT_REG_SZ));
    if (!image) {
        context.Log(L"Mount a Windows ISO that matches this edition, then run DISM FIX again.");
        context.Explain({"MATCHING ISO NEEDED", "MOUNT WINDOWS INSTALL MEDIA",
            "Use official media matching your version, language and edition. Retry after mounting.",
            L"استخدم نسخة رسمية مطابقة لإصدار ويندوز ولغته ومعماريته. افتح ملف النسخة ثم أعد المحاولة."});
        return TaskOutcome::Failed("NEED ISO");
    }

    const auto question = L"Confirm trusted Windows media with the correct language and current patch level.\n" + image->path;
    if (context.Ask(PromptKind::Iso, question) != IDYES || context.IsCancelled())
        return TaskOutcome::Skipped("NO SOURCE");
    context.SetDetail("ISO SOURCE");
    context.SetProgress(0);
    const std::wstring source = std::format(L"{}:{}:{}", image->compressed ? L"esd" : L"wim", image->path, image->index);
    const ProcessResult result = RunTool(
        context, paths::SystemTool(L"dism.exe") + L" /Online /Cleanup-Image /RestoreHealth /Source:" + source + L" /LimitAccess", {}, true);
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    if (result.started && result.exitCode == ERROR_SUCCESS_REBOOT_REQUIRED) return TaskOutcome::Ok("ISO RESTART", true);
    if (result.started && result.exitCode == 0) return TaskOutcome::Ok("ISO COMPLETE");
    context.Explain(servicing::Error(result.exitCode));
    return TaskOutcome::Failed("REPAIR FAILED");
}

static bool OpenRecoverySettings()
{
    const auto token = UnelevatedUserToken();
    if (!token) return false;
    const auto explorer = paths::WindowsDirectory() / L"explorer.exe";
    auto command = paths::Quoted(explorer) + L" ms-settings:recovery";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessWithTokenW(token.Get(), 0, explorer.c_str(), command.data(), 0, nullptr,
                                 explorer.parent_path().c_str(), &startup, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

TaskOutcome UpdateRepair(TaskContext& context)
{
    context.SetDetail("UPDATE HISTORY");
    std::wstring intro;
    try {
        for (const auto& issue : servicing::RecentIssues()) {
            if (issue.code != 0x800F081F) continue;
            intro = std::format(L"0x800F081F  /  {} attempt(s)  /  {}\n\n", issue.attempts, issue.event.time);
            context.Finding(issue.event.message);
            context.Explain(servicing::Error(issue.code));
            break;
        }
    } catch (...) {
        context.Log(L"Windows Update history unavailable");
    }
    if (context.IsCancelled()) return TaskOutcome::Cancelled();
    context.SetDetail("CHOOSE REPAIR");
    const int choice = context.Ask(PromptKind::UpdateRepair, std::move(intro));
    if (!choice) return TaskOutcome::Failed("DIALOG ERROR");
    if (context.IsCancelled()) return TaskOutcome::Cancelled();
    if (choice == kRecoveryChoice) {
        const bool launched = OpenRecoverySettings();
        context.Explain({"WINDOWS 11 RECOVERY", "FIX PROBLEMS USING WINDOWS UPDATE",
            "Choose Reinstall now. Avoid Reset PC. Use stable power. After restart, retry the update.",
            L"اختر إعادة التثبيت الآن وليس إعادة ضبط الكمبيوتر. تأكد من استقرار الكهرباء ثم أعد التحديث بعد التشغيل."});
        return TaskOutcome::Warning(launched ? "FINISH IN SETTINGS" : "OPEN RECOVERY");
    }
    if (choice != kMediaChoice) return TaskOutcome::Skipped("USER SKIPPED");
    auto outcome = RepairFromMedia(context);
    if (context.IsCancelled()) return TaskOutcome::Cancelled();
    if (outcome.status != TaskStatus::Ok || outcome.restartRequired) return outcome;
    context.SetDetail("VERIFYING");
    const auto check = ScanComponentStore(context);
    if (check.status == TaskStatus::Cancelled) return check;
    context.Explain({"CHECK WINDOWS UPDATE", "INSTALLATION UNVERIFIED",
        "Retry the update. If it fails again, open WU FIX and choose Windows 11 Recovery.",
        L"أعد محاولة تثبيت التحديث. إذا فشل مجددًا اختر استرداد ويندوز من إصلاح التحديثات."});
    return TaskOutcome::Warning(check.status == TaskStatus::Ok ? "RETRY UPDATE" : "CHECK STORE", check.restartRequired);
}

TaskOutcome AutomaticDismResult(TaskContext& context, HRESULT status)
{
    if (context.IsCancelled()) return TaskOutcome::Cancelled();
    switch (static_cast<DWORD>(status)) {
    case 0x800F081F: // CBS_E_SOURCE_MISSING
    case 0x800F0906: // CBS_E_DOWNLOAD_FAILURE
    case 0x800F0907: // CBS_E_GROUPPOLICY_DISALLOWED
    case 0x80072EE2:
    case 0x80072EFD:
    case 0x8024402C:
    case static_cast<DWORD>(HRESULT_FROM_WIN32(ERROR_NETWORK_UNREACHABLE)):
        context.Log(L"Online source unavailable. No repair confirmed. Retry online or mount matching Windows media.");
        context.Explain({"DISM FIX", "SOURCE UNAVAILABLE",
            "Repair incomplete. Retry online or mount a matching Windows ISO and run DISM FIX manually.",
            L"الإصلاح لم يكتمل. أعد المحاولة بالإنترنت أو ركّب نسخة ويندوز مطابقة وشغّل إصلاح المكونات يدويًا."});
        return TaskOutcome::Warning("NEED SOURCE");
    default:
        context.Explain(servicing::Error(static_cast<DWORD>(status)));
        return TaskOutcome::Failed("DISM ERROR");
    }
}

TaskOutcome RepairComponentStore(TaskContext& context)
{
    HRESULT status = HRESULT_FROM_WIN32(ERROR_NETWORK_UNREACHABLE);
    if (context.IsOnline()) {
        const ComponentStore store;
        if (store.IsOpen()) {
            context.SetDetail("WINDOWS UPDATE");
            status = store.RestoreHealth(context.CancelEvent(), ReportTo(context));
            if (context.IsCancelled()) return TaskOutcome::Cancelled();
            if (SUCCEEDED(status)) return TaskOutcome::Ok("REPAIRED", status == ERROR_SUCCESS_REBOOT_REQUIRED);
            context.Log(std::format(L"RestoreHealth failed (0x{:08X}): {}", static_cast<DWORD>(status), ComponentStore::LastError()));
        } else {
            status = E_HANDLE;
            context.Log(L"DISM session failed: " + ComponentStore::LastError());
        }
    }
    if (context.Automatic()) return AutomaticDismResult(context, status);
    return RepairFromMedia(context);
}

TaskOutcome RepairSystemFiles(TaskContext& context)
{
    context.SetDetail("SCANNING");
    const SfcRun run = RunSystemFileChecker(context, L"/scannow");
    if (run.process.cancelled) {
        return TaskOutcome::Cancelled();
    }

    switch (run.verdict) {
    case SfcVerdict::Clean:
        return TaskOutcome::Ok("NO VIOLATIONS");
    case SfcVerdict::Repaired:
        context.Log(L"Restart, then run SFC FIX again to confirm nothing is left.");
        return TaskOutcome::Ok("REPAIRED", true);
    case SfcVerdict::Unrepaired: {
        const std::filesystem::path details = paths::Desktop() / L"sfcdetails.txt";
        if (ExportRepairDetails(details)) {
            context.Log(L"Unrepaired files listed in " + details.wstring());
        }
        return TaskOutcome::Failed("SEE DESKTOP");
    }
    case SfcVerdict::RepairPending:
        return TaskOutcome::Warning("RESTART FIRST", true);
    case SfcVerdict::ViolationsFound:
        return TaskOutcome::Warning("CORRUPT FILES");
    case SfcVerdict::Failed:
        return TaskOutcome::Failed("SFC FAILED");
    case SfcVerdict::Unknown:
        break;
    }
    return TaskOutcome::Warning("SEE LOG");
}

static TaskOutcome ScheduleVolume(TaskContext& context, const std::wstring& drive, const std::wstring& expected)
{
    if (!expected.empty()) {
        wchar_t guid[MAX_PATH]{};
        const auto root = drive + L"\\";
        if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED ||
            !GetVolumeNameForVolumeMountPointW(root.c_str(), guid, MAX_PATH) || expected != guid) {
            context.Log(L"Volume removed or reassigned: " + drive);
            return TaskOutcome::Warning("VOLUME CHANGED");
        }
    }
    context.SetDetail("SCHEDULING " + text::Narrow(drive));
    const auto tool = paths::SystemTool(L"fsutil.exe") + L" dirty ";
    const auto set = RunTool(context, tool + L"set " + drive);
    if (set.cancelled) return TaskOutcome::Cancelled();
    if (!set.started || set.exitCode != 0) return TaskOutcome::Failed("SET FAILED");

    context.SetDetail("VERIFYING");
    const auto query = RunTool(context, tool + L"query " + drive);
    // fsutil's text is localized. Verify the bit directly, not by parsing that text.
    const UniqueHandle volume(CreateFileW((L"\\\\.\\" + drive).c_str(), GENERIC_READ,
                                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
    ULONG flags{};
    DWORD bytes{};
    if (!query.started || query.cancelled || query.exitCode != 0 || !volume ||
        !DeviceIoControl(volume.Get(), FSCTL_IS_VOLUME_DIRTY, nullptr, 0, &flags, sizeof(flags), &bytes, nullptr) ||
        bytes < sizeof(flags)) return TaskOutcome::Warning("CHECK DIRTY BIT", true);
    return (flags & VOLUME_IS_DIRTY) ? TaskOutcome::Ok("AT RESTART", true) : TaskOutcome::Failed("NOT SCHEDULED");
}

TaskOutcome ScheduleDiskRepair(TaskContext& context)
{
    const auto targets = context.RepairVolumes();
    if (targets.empty()) return TaskOutcome::Skipped("NO TARGET");
    std::string scheduled;
    bool failed = false, warning = false, restart = false;
    for (const auto& [letter, guid] : targets) {
        if (context.IsCancelled()) return TaskOutcome::Cancelled();
        if (letter < L'A' || letter > L'Z') return TaskOutcome::Failed("INVALID DRIVE");
        const auto drive = std::wstring(1, letter) + L":";
        const auto result = ScheduleVolume(context, drive, guid);
        context.Finding(drive + L" " + text::Widen(result.summary));
        if (result.status == TaskStatus::Cancelled) return result;
        restart |= result.restartRequired;
        failed |= result.status == TaskStatus::Failed;
        warning |= result.status == TaskStatus::Warning;
        if (result.status == TaskStatus::Ok) scheduled += text::Narrow(drive);
        if (targets.size() == 1 && result.status != TaskStatus::Ok) return result;
    }
    if (failed && !restart) return TaskOutcome::Failed("NOT SCHEDULED");
    if (failed || warning) return TaskOutcome::Warning("CHECK RESULTS", restart);
    return TaskOutcome::Ok("RESTART " + scheduled, true);
}

bool MoveAside(const std::filesystem::path& folder)
{
    if (!paths::Exists(folder)) return true;
    auto backup = folder;
    backup += L".old";
    auto previous = backup;
    previous += std::format(L"-{}", GetTickCount64());
    const bool rotate = paths::Exists(backup);
    if (rotate && !MoveFileExW(backup.c_str(), previous.c_str(), 0)) return false;
    if (!MoveFileExW(folder.c_str(), backup.c_str(), 0)) {
        if (rotate) MoveFileExW(previous.c_str(), backup.c_str(), 0);
        return false;
    }

    // Only prune numbered backups once the current cache is safely in .old.
    const auto prefix = backup.filename().wstring() + L"-";
    std::error_code ec;
    std::filesystem::directory_iterator it(folder.parent_path(), ec), end;
    std::vector<std::filesystem::path> stale;
    for (; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().wstring();
        if (!name.starts_with(prefix) || name.size() == prefix.size() ||
            name.find_first_not_of(L"0123456789", prefix.size()) != std::wstring::npos) continue;
        const auto attrs = GetFileAttributesW(it->path().c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT))
            stale.push_back(it->path());
    }
    bool ok = !ec;
    for (const auto& old : stale) if (!RemoveTree(old)) ok = false;
    return ok;
}

TaskOutcome ResetWindowsUpdate(TaskContext& context)
{
    context.SetDetail("STOPPING SERVICES");
    services::PauseGroup paused;
    for (const std::wstring_view service : kUpdateServices) {
        if (!paused.Pause(service)) {
            context.Log(L"Could not stop " + std::wstring(service));
            return TaskOutcome::Failed("SERVICE BUSY");
        }
    }
    context.SetProgress(35);

    context.SetDetail("RESETTING CACHE");
    const bool distributionMoved = MoveAside(paths::WindowsDirectory() / L"SoftwareDistribution");
    const bool catalogMoved = MoveAside(paths::SystemDirectory() / L"catroot2");
    if (!distributionMoved) {
        context.Log(L"SoftwareDistribution reset or old backup removal incomplete");
    }
    if (!catalogMoved) {
        context.Log(L"catroot2 reset or old backup removal incomplete");
    }
    context.SetProgress(70);

    context.SetDetail("STARTING SERVICES");
    const bool started = paused.Resume();
    if (distributionMoved && catalogMoved && started) {
        return TaskOutcome::Ok("RESET DONE");
    }
    return TaskOutcome::Warning("PARTIAL RESET");
}

TaskOutcome RebuildIconCache(TaskContext& context)
{
    context.SetDetail("CLOSING EXPLORER");
    const UniqueHandle userToken = UnelevatedUserToken();
    if (!userToken) return TaskOutcome::Skipped("NO USER");
    context.Log(std::format(L"Closed {} Explorer process(es)", CloseExplorer()));
    context.SetProgress(40);

    context.SetDetail("DELETING CACHE");
    const CleanStats stats = DeleteIconCaches();
    context.Log(std::format(L"Deleted {} cache file(s), {} locked or denied, {} errors",
                            stats.filesDeleted, stats.filesSkipped - stats.errors, stats.errors));
    context.SetProgress(70);

    context.SetDetail("STARTING EXPLORER");
    if (!WaitForShell(std::chrono::seconds(3)) && !LaunchExplorer(userToken.Get())) {
        context.Log(L"Explorer did not start. Press Ctrl+Shift+Esc, choose Run new task, and type explorer.exe");
        return TaskOutcome::Failed("EXPLORER DOWN");
    }
    if (stats.errors) return TaskOutcome::Warning(std::format("{} ERRORS", stats.errors));
    return TaskOutcome::Ok(FreedSummary(stats.bytesFreed));
}

TaskOutcome ScheduleMemoryTest(TaskContext& context)
{
    context.SetDetail("SCHEDULING");
    const ProcessResult result = RunTool(context, paths::SystemTool(L"bcdedit.exe") + L" /bootsequence {memdiag}");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    return result.exitCode == 0 ? TaskOutcome::Ok("AT RESTART", true) : TaskOutcome::Failed("BCD ERROR");
}

}
