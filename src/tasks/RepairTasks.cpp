#include "tasks/Tasks.h"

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
constexpr wchar_t kSessionManagerKey[] = LR"(SYSTEM\CurrentControlSet\Control\Session Manager)";
constexpr std::wstring_view kUpdateServices[] = {L"wuauserv", L"bits", L"cryptsvc", L"msiserver"};
constexpr std::wstring_view kUpdateServicesStartOrder[] = {L"cryptsvc", L"bits", L"wuauserv"};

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

bool IsDiskCheckScheduled(const std::wstring& drive)
{
    const std::wstring bootExecute = ReadRegistryText(kSessionManagerKey, L"BootExecute", RRF_RT_REG_MULTI_SZ);
    return text::ContainsInsensitive(bootExecute, LR"(\??\)" + drive);
}

std::vector<std::wstring> ReadBootExecute()
{
    std::vector<std::wstring> entries;
    DWORD size = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kSessionManagerKey, L"BootExecute", RRF_RT_REG_MULTI_SZ, nullptr, nullptr, &size) !=
        ERROR_SUCCESS) {
        return entries;
    }
    std::wstring block(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kSessionManagerKey, L"BootExecute", RRF_RT_REG_MULTI_SZ, nullptr, block.data(), &size) !=
        ERROR_SUCCESS) {
        return entries;
    }
    for (size_t start = 0; start < block.size();) {
        const size_t end = block.find(L'\0', start);
        const size_t stop = end == std::wstring::npos ? block.size() : end;
        if (stop > start) {
            entries.emplace_back(block, start, stop - start);
        }
        start = stop + 1;
    }
    return entries;
}

// Answering chkdsk's "Y/N" prompt only works on English Windows; this is the same
// entry chkdsk writes itself, so it schedules the check on any display language.
bool ScheduleCheckAtBoot(const std::wstring& drive)
{
    std::vector<std::wstring> entries = ReadBootExecute();
    const std::wstring check = LR"(autocheck autochk /r \??\)" + drive;
    const auto standard = std::ranges::find_if(entries, [](const std::wstring& entry) {
        return text::StartsWithInsensitive(entry, L"autocheck autochk *");
    });
    entries.insert(standard, check);

    std::wstring block;
    for (const std::wstring& entry : entries) {
        block += entry;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return RegSetKeyValueW(HKEY_LOCAL_MACHINE, kSessionManagerKey, L"BootExecute", REG_MULTI_SZ, block.data(),
                           static_cast<DWORD>(block.size() * sizeof(wchar_t))) == ERROR_SUCCESS;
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

bool MoveAside(const std::filesystem::path& folder)
{
    if (!paths::Exists(folder)) {
        return true;
    }
    std::filesystem::path target = folder;
    target += L".old";
    if (paths::Exists(target)) {
        RemoveTree(target);
    }
    if (paths::Exists(target)) {
        target = folder;
        target += std::format(L".old-{}", GetTickCount64());
    }
    return MoveFileExW(folder.c_str(), target.c_str(), 0) != FALSE;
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
    if (!SRSetRestorePointW(&point, &status)) {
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

TaskOutcome RepairComponentStore(TaskContext& context)
{
    {
        const ComponentStore store;
        if (store.IsOpen()) {
            context.SetDetail("WINDOWS UPDATE");
            if (store.RestoreHealth(context.CancelEvent(), ReportTo(context))) {
                return TaskOutcome::Ok("REPAIRED");
            }
            if (context.IsCancelled()) {
                return TaskOutcome::Cancelled();
            }
            context.Log(L"RestoreHealth from Windows Update failed: " + ComponentStore::LastError());
        } else {
            context.Log(L"DISM session failed: " + ComponentStore::LastError());
        }
    }

    context.SetDetail("LOOKING FOR ISO");
    const auto image = FindInstallImage(ReadRegistryText(kCurrentVersionKey, L"EditionID", RRF_RT_REG_SZ));
    if (!image) {
        context.Log(L"Mount a Windows ISO that matches this edition, then run DISM FIX again.");
        return TaskOutcome::Failed("NEED ISO");
    }

    context.SetDetail("ISO SOURCE");
    context.SetProgress(0);
    const std::wstring source = std::format(L"{}:{}:{}", image->compressed ? L"esd" : L"wim", image->path, image->index);
    const ProcessResult result = RunTool(
        context, paths::SystemTool(L"dism.exe") + L" /Online /Cleanup-Image /RestoreHealth /Source:" + source + L" /LimitAccess");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    return result.exitCode == 0 ? TaskOutcome::Ok("REPAIRED ISO") : TaskOutcome::Failed("REPAIR FAILED");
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

TaskOutcome ScheduleDiskRepair(TaskContext& context)
{
    const std::wstring drive = paths::SystemDrive();
    context.SetDetail("SCHEDULING");
    const ProcessResult result = RunTool(context, paths::SystemTool(L"chkdsk.exe") + L" " + drive + L" /f /r", "Y\r\n");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    if (!IsDiskCheckScheduled(drive)) {
        context.Log(L"chkdsk did not take the confirmation, scheduling the boot-time check directly");
        if (!ScheduleCheckAtBoot(drive)) {
            context.Log(L"Could not update the BootExecute registry value");
        }
    }
    return IsDiskCheckScheduled(drive) ? TaskOutcome::Ok("AT RESTART", true) : TaskOutcome::Failed("NOT SCHEDULED");
}

TaskOutcome ResetWindowsUpdate(TaskContext& context)
{
    context.SetDetail("STOPPING SERVICES");
    for (const std::wstring_view service : kUpdateServices) {
        if (!services::Stop(service)) {
            context.Log(L"Could not stop " + std::wstring(service));
        }
    }
    context.SetProgress(35);

    context.SetDetail("RESETTING CACHE");
    const bool distributionMoved = MoveAside(paths::WindowsDirectory() / L"SoftwareDistribution");
    const bool catalogMoved = MoveAside(paths::SystemDirectory() / L"catroot2");
    if (!distributionMoved) {
        context.Log(L"SoftwareDistribution is still in use and was not reset");
    }
    if (!catalogMoved) {
        context.Log(L"catroot2 is still in use and was not reset");
    }
    context.SetProgress(70);

    context.SetDetail("STARTING SERVICES");
    bool started = true;
    for (const std::wstring_view service : kUpdateServicesStartOrder) {
        if (!services::Start(service)) {
            context.Log(L"Could not start " + std::wstring(service));
            started = false;
        }
    }

    if (distributionMoved && catalogMoved && started) {
        return TaskOutcome::Ok("RESET DONE");
    }
    return TaskOutcome::Warning("PARTIAL RESET");
}

TaskOutcome RebuildIconCache(TaskContext& context)
{
    context.SetDetail("CLOSING EXPLORER");
    const UniqueHandle userToken = UnelevatedUserToken();
    context.Log(std::format(L"Closed {} Explorer process(es)", CloseExplorer()));
    context.SetProgress(40);

    context.SetDetail("DELETING CACHE");
    const CleanStats stats = DeleteIconCaches();
    context.Log(std::format(L"Deleted {} cache file(s), {} still locked", stats.filesDeleted, stats.filesSkipped));
    context.SetProgress(70);

    context.SetDetail("STARTING EXPLORER");
    if (!WaitForShell(std::chrono::seconds(3)) && !LaunchExplorer(userToken.Get())) {
        context.Log(L"Explorer did not start. Press Ctrl+Shift+Esc, choose Run new task, and type explorer.exe");
        return TaskOutcome::Failed("EXPLORER DOWN");
    }
    return TaskOutcome::Ok(std::format("{} CACHES", stats.filesDeleted));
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
