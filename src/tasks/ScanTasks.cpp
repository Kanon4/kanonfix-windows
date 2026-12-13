#include "tasks/Tasks.h"

#include "platform/ComponentStore.h"
#include "platform/EventLog.h"
#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/Text.h"
#include "platform/Wmi.h"
#include "tasks/ToolSupport.h"

#include <Windows.h>
#include <SetupAPI.h>
#include <cfgmgr32.h>

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <cwchar>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>

namespace kf::tasks {

namespace {

constexpr wchar_t kDiskEventQuery[] =
    L"*[System[Provider[@Name='disk' or @Name='Ntfs' or @Name='Microsoft-Windows-Ntfs' or @Name='storahci' or @Name='stornvme']"
    L" and (EventID=7 or EventID=11 or EventID=51 or EventID=52 or EventID=55 or EventID=129 or EventID=153)"
    L" and TimeCreated[timediff(@SystemTime) <= 2592000000]]]";

constexpr wchar_t kBugCheckQuery[] =
    L"*[System[Provider[@Name='Microsoft-Windows-WER-SystemErrorReporting'] and EventID=1001"
    L" and TimeCreated[timediff(@SystemTime) <= 7776000000]]]";

constexpr wchar_t kPowerLossQuery[] =
    L"*[System[Provider[@Name='Microsoft-Windows-Kernel-Power'] and EventID=41"
    L" and TimeCreated[timediff(@SystemTime) <= 2592000000]]]";

constexpr std::int64_t kHealthy = 0;
constexpr std::int64_t kHealthWarning = 1;
constexpr std::int64_t kHealthUnhealthy = 2;
constexpr std::int64_t kWornOutPercent = 90;

std::wstring_view HealthName(std::int64_t health)
{
    switch (health) {
    case kHealthy:
        return L"Healthy";
    case kHealthWarning:
        return L"Warning";
    case kHealthUnhealthy:
        return L"Unhealthy";
    default:
        return L"Unknown";
    }
}

std::wstring Shown(const std::optional<std::int64_t>& value)
{
    return value ? std::to_wstring(*value) : std::wstring(L"-");
}

struct DriveCounters {
    std::optional<std::int64_t> hours;
    std::optional<std::int64_t> wear;
    std::optional<std::int64_t> temperature;
    std::optional<std::int64_t> readErrors;
    std::optional<std::int64_t> writeErrors;
};

DriveCounters ReadCounters(const WmiConnection& storage, IWbemClassObject* disk)
{
    DriveCounters counters;
    const WmiObjectPtr output = storage.Invoke(disk, L"GetStorageReliabilityCounter");
    if (!output) {
        return counters;
    }
    const WmiObjectPtr counter = WmiEmbeddedObject(output.Get(), L"StorageReliabilityCounter");
    if (!counter) {
        return counters;
    }
    counters.hours = WmiInteger(counter.Get(), L"PowerOnHours");
    counters.wear = WmiInteger(counter.Get(), L"Wear");
    counters.temperature = WmiInteger(counter.Get(), L"Temperature");
    counters.readErrors = WmiInteger(counter.Get(), L"ReadErrorsTotal");
    counters.writeErrors = WmiInteger(counter.Get(), L"WriteErrorsTotal");
    return counters;
}

std::optional<unsigned> NumberAfter(std::wstring_view text, std::wstring_view marker)
{
    const size_t at = text.find(marker);
    if (at == std::wstring_view::npos) {
        return std::nullopt;
    }
    size_t position = at + marker.size();
    unsigned number = 0;
    bool found = false;
    while (position < text.size() && std::iswdigit(text[position])) {
        number = number * 10 + static_cast<unsigned>(text[position] - L'0');
        found = true;
        ++position;
    }
    return found ? std::optional<unsigned>(number) : std::nullopt;
}

std::optional<unsigned> DiskNumberOf(std::wstring_view message)
{
    if (const auto disk = NumberAfter(message, L"Harddisk")) {
        return disk;
    }
    return NumberAfter(message, L"Disk ");
}

bool IsDiskConnected(unsigned number)
{
    const UniqueHandle disk(CreateFileW(std::format(LR"(\\.\PhysicalDrive{})", number).c_str(), 0,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
    return disk.IsValid();
}

std::wstring_view ProblemDescription(ULONG code)
{
    switch (code) {
    case 1:
        return L"not configured correctly";
    case 3:
        return L"driver may be corrupted";
    case 10:
        return L"device cannot start";
    case 12:
        return L"not enough free resources";
    case 14:
        return L"needs a restart";
    case 18:
        return L"drivers need reinstalling";
    case 19:
        return L"configuration in the registry is damaged";
    case 24:
        return L"device not present or not working";
    case 28:
        return L"drivers are not installed";
    case 31:
        return L"not working properly";
    case 32:
        return L"driver start type is disabled";
    case 37:
        return L"driver failed to initialize";
    case 39:
        return L"driver is missing or corrupted";
    case 43:
        return L"Windows stopped the device after it reported problems";
    case 45:
        return L"device is not connected";
    case 48:
        return L"driver is blocked";
    case 52:
        return L"driver signature cannot be verified";
    default:
        return L"see Device Manager";
    }
}

std::wstring DeviceName(HDEVINFO devices, SP_DEVINFO_DATA& device)
{
    for (const DWORD property : {SPDRP_FRIENDLYNAME, SPDRP_DEVICEDESC}) {
        wchar_t buffer[512]{};
        if (SetupDiGetDeviceRegistryPropertyW(devices, &device, property, nullptr, reinterpret_cast<BYTE*>(buffer),
                                              sizeof(buffer) - sizeof(wchar_t), nullptr)) {
            return buffer;
        }
    }
    return L"Unknown device";
}

std::wstring_view BugCheckName(unsigned long code)
{
    switch (code) {
    case 0x0A:
        return L"IRQL_NOT_LESS_OR_EQUAL";
    case 0x1A:
        return L"MEMORY_MANAGEMENT";
    case 0x1E:
        return L"KMODE_EXCEPTION_NOT_HANDLED";
    case 0x3B:
        return L"SYSTEM_SERVICE_EXCEPTION";
    case 0x50:
        return L"PAGE_FAULT_IN_NONPAGED_AREA";
    case 0x7E:
        return L"SYSTEM_THREAD_EXCEPTION_NOT_HANDLED";
    case 0x9F:
        return L"DRIVER_POWER_STATE_FAILURE";
    case 0xC2:
        return L"BAD_POOL_CALLER";
    case 0xD1:
        return L"DRIVER_IRQL_NOT_LESS_OR_EQUAL";
    case 0xEF:
        return L"CRITICAL_PROCESS_DIED";
    case 0x116:
        return L"VIDEO_TDR_FAILURE";
    case 0x124:
        return L"WHEA_UNCORRECTABLE_ERROR";
    case 0x133:
        return L"DPC_WATCHDOG_VIOLATION";
    case 0x139:
        return L"KERNEL_SECURITY_CHECK_FAILURE";
    case 0x19:
        return L"BAD_POOL_HEADER";
    default:
        return L"UNLISTED_BUGCHECK";
    }
}

std::optional<unsigned long> BugCheckCode(std::wstring_view message)
{
    const size_t at = message.find(L"0x");
    if (at == std::wstring_view::npos) {
        return std::nullopt;
    }
    const std::wstring digits(message.substr(at + 2, 16));
    wchar_t* end = nullptr;
    const unsigned long code = std::wcstoul(digits.c_str(), &end, 16);
    return end != digits.c_str() ? std::optional<unsigned long>(code) : std::nullopt;
}

std::size_t CountRecentMinidumps()
{
    std::error_code error;
    std::size_t count = 0;
    const auto limit = std::filesystem::file_time_type::clock::now() - std::chrono::days(90);
    for (const auto& entry : std::filesystem::directory_iterator(paths::WindowsDirectory() / L"Minidump", error)) {
        if (text::EndsWithInsensitive(entry.path().filename().wstring(), L".dmp") && entry.last_write_time(error) >= limit) {
            ++count;
        }
    }
    return count;
}

}

TaskOutcome ScanComponentStore(TaskContext& context)
{
    const ComponentStore store;
    if (!store.IsOpen()) {
        context.Log(L"DISM session failed: " + ComponentStore::LastError());
        return TaskOutcome::Failed("DISM ERROR");
    }

    context.SetDetail("SCANNING STORE");
    switch (store.CheckHealth(context.CancelEvent(), ReportTo(context))) {
    case ImageHealth::Healthy:
        return TaskOutcome::Ok("HEALTHY");
    case ImageHealth::Repairable:
        return TaskOutcome::Warning("REPAIRABLE").WithRepair();
    case ImageHealth::NotRepairable:
        return TaskOutcome::Failed("NOT REPAIRABLE");
    case ImageHealth::Unknown:
        break;
    }
    if (context.IsCancelled()) {
        return TaskOutcome::Cancelled();
    }
    context.Log(L"DISM scan failed: " + ComponentStore::LastError());
    return TaskOutcome::Failed("DISM ERROR");
}

TaskOutcome VerifySystemFiles(TaskContext& context)
{
    context.SetDetail("VERIFYING");
    const SfcRun run = RunSystemFileChecker(context, L"/verifyonly");
    if (run.process.cancelled) {
        return TaskOutcome::Cancelled();
    }
    switch (run.verdict) {
    case SfcVerdict::Clean:
        return TaskOutcome::Ok("NO VIOLATIONS");
    case SfcVerdict::ViolationsFound:
    case SfcVerdict::Unrepaired:
    case SfcVerdict::Repaired:
        return TaskOutcome::Warning("CORRUPT FILES").WithRepair();
    case SfcVerdict::RepairPending:
        return TaskOutcome::Warning("RESTART FIRST", true);
    case SfcVerdict::Failed:
        return TaskOutcome::Failed("SFC FAILED");
    case SfcVerdict::Unknown:
        break;
    }
    return TaskOutcome::Warning("SEE LOG");
}

TaskOutcome ScanSystemDrive(TaskContext& context)
{
    const std::wstring drive = paths::SystemDrive();
    context.SetDetail("SCANNING " + text::Narrow(drive));
    const ProcessResult result = RunTool(context, paths::SystemTool(L"chkdsk.exe") + L" " + drive + L" /scan");
    if (result.cancelled) {
        return TaskOutcome::Cancelled();
    }
    switch (result.exitCode) {
    case 0:
        return TaskOutcome::Ok("NO PROBLEMS");
    case 2:
        return TaskOutcome::Warning("CHECK LOG");
    case 1:
        return TaskOutcome::Ok("FIXED ONLINE");
    case 3:
        return TaskOutcome::Warning("NEEDS REVIEW");
    default:
        return TaskOutcome::Failed("CHKDSK ERROR");
    }
}

TaskOutcome ReadDriveHealth(TaskContext& context)
{
    const WmiConnection storage(LR"(ROOT\Microsoft\Windows\Storage)");
    if (!storage.IsConnected()) {
        context.Log(L"Could not connect to the storage WMI namespace");
        return TaskOutcome::Failed("WMI ERROR");
    }

    context.SetDetail("READING SMART");
    const std::vector<WmiObjectPtr> disks = storage.Query(L"SELECT * FROM MSFT_PhysicalDisk");
    if (disks.empty()) {
        return TaskOutcome::Warning("NO DRIVES");
    }

    std::size_t healthy = 0;
    std::size_t warnings = 0;
    std::size_t failing = 0;
    for (std::size_t index = 0; index < disks.size(); ++index) {
        IWbemClassObject* disk = disks[index].Get();
        const std::int64_t health = WmiInteger(disk, L"HealthStatus").value_or(-1);
        const DriveCounters counters = ReadCounters(storage, disk);
        context.Log(std::format(L"{}: {}, wear {}%, {} C, read errors {}, write errors {}", WmiString(disk, L"FriendlyName"),
                                HealthName(health), Shown(counters.wear), Shown(counters.temperature),
                                Shown(counters.readErrors), Shown(counters.writeErrors)));

        context.Finding(std::format(L"DISK {} {} / {} C / WEAR {}%", index + 1, HealthName(health), Shown(counters.temperature), Shown(counters.wear)));
        if (counters.hours) context.Finding(std::format(L"POWER ON {} HOURS", *counters.hours));
        if (health == kHealthUnhealthy) {
            ++failing;
        } else if (health != kHealthy || counters.wear.value_or(0) >= kWornOutPercent) {
            ++warnings;
        } else {
            ++healthy;
        }
        context.SetProgress(static_cast<int>((index + 1) * 100 / disks.size()));
    }

    if (failing > 0) {
        context.Log(L"A drive reports Unhealthy. Back up your files now.");
        return TaskOutcome::Failed("BACKUP NOW");
    }
    if (warnings > 0) {
        return TaskOutcome::Warning(std::format("{} DRIVE WARN", warnings));
    }
    return TaskOutcome::Ok(std::format("{} DRIVES OK", healthy));
}

TaskOutcome ReviewDiskEvents(TaskContext& context)
{
    context.SetDetail("READING LOG");
    const std::vector<EventEntry> events = QueryEvents(L"System", kDiskEventQuery, 500);

    std::map<unsigned, bool> connectedDisks;
    std::size_t onConnected = 0;
    std::size_t onRemoved = 0;
    for (const EventEntry& event : events) {
        bool connected = true;
        if (const auto disk = DiskNumberOf(event.message)) {
            const auto [entry, inserted] = connectedDisks.try_emplace(*disk, false);
            if (inserted) {
                entry->second = IsDiskConnected(*disk);
            }
            connected = entry->second;
        }
        ++(connected ? onConnected : onRemoved);
        context.Log(std::format(L"{} {} {}: {}", event.time, event.provider, event.id, event.message));
    }

    if (events.empty()) {
        return TaskOutcome::Ok("NO ERRORS");
    }
    if (onConnected == 0) {
        context.Log(L"All errors belong to a disk that is not connected now, likely a USB drive. "
                    L"Run chkdsk X: /f on it the next time you plug it in.");
        return TaskOutcome::Warning("REMOVED DISK");
    }
    return TaskOutcome::Warning(std::format("{} DISK ERRORS", onConnected));
}

TaskOutcome ReviewDrivers(TaskContext& context)
{
    context.SetDetail("CHECKING DEVICES");
    const HDEVINFO devices = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE) {
        return TaskOutcome::Failed("SETUPAPI ERROR");
    }

    std::size_t problems = 0;
    std::size_t disabled = 0;
    SP_DEVINFO_DATA device{};
    device.cbSize = sizeof(device);
    for (DWORD index = 0; SetupDiEnumDeviceInfo(devices, index, &device); ++index) {
        ULONG status = 0;
        ULONG problem = 0;
        if (CM_Get_DevNode_Status(&status, &problem, device.DevInst, 0) != CR_SUCCESS || (status & DN_HAS_PROBLEM) == 0) {
            continue;
        }
        if (problem == CM_PROB_DISABLED) {
            ++disabled;
            continue;
        }
        ++problems;
        context.Log(std::format(L"{}: code {}, {}", DeviceName(devices, device), problem, ProblemDescription(problem)));
    }
    const bool complete = GetLastError() == ERROR_NO_MORE_ITEMS;
    SetupDiDestroyDeviceInfoList(devices);
    if (!complete) return TaskOutcome::Failed("DEVICE QUERY");

    if (disabled > 0) {
        context.Log(std::format(L"{} device(s) are disabled by the user", disabled));
    }
    return problems == 0 ? TaskOutcome::Ok("ALL WORKING") : TaskOutcome::Warning(std::format("{} DEVICE ERR", problems));
}

TaskOutcome ReviewCrashes(TaskContext& context)
{
    context.SetDetail("READING CRASHES");
    const std::vector<EventEntry> crashes = QueryEvents(L"System", kBugCheckQuery, 200);
    context.SetProgress(50);
    const std::vector<EventEntry> powerLosses = QueryEvents(L"System", kPowerLossQuery, 200);
    context.SetProgress(80);

    std::map<unsigned long, std::size_t> causes;
    for (const EventEntry& crash : crashes) {
        const auto code = BugCheckCode(crash.message);
        if (code) {
            ++causes[*code];
        }
        context.Log(std::format(L"{} blue screen: {}", crash.time, code ? BugCheckName(*code) : L"unknown code"));
    }
    for (const EventEntry& loss : powerLosses) {
        context.Log(std::format(L"{} unexpected shutdown", loss.time));
    }
    context.Finding(std::format(L"{} recent minidump file(s)", CountRecentMinidumps()));

    if (!causes.empty()) {
        const auto top = std::ranges::max_element(causes, {}, &std::pair<const unsigned long, std::size_t>::second);
        context.Finding(std::format(L"Most frequent code: {} (0x{:X})", BugCheckName(top->first), top->first));
    }
    if (!crashes.empty()) {
        return TaskOutcome::Warning(std::format("{} BSOD 90D", crashes.size()));
    }
    if (!powerLosses.empty()) {
        return TaskOutcome::Warning(std::format("{} POWER LOSS", powerLosses.size()));
    }
    return TaskOutcome::Ok("NO CRASHES");
}

}
