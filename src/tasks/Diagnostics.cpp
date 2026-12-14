#include "tasks/Tasks.h"
#include "tasks/Servicing.h"
#include "tasks/ToolSupport.h"
#include "platform/EventLog.h"
#include "platform/FileCleaner.h"
#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/Services.h"
#include "platform/Text.h"
#include "platform/UserSession.h"
#include "platform/Wmi.h"
#include <set>
#include <winsock2.h>
#include <winioctl.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <winhttp.h>
#include <wlanapi.h>
#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace kf::tasks {
namespace {
constexpr auto mib = 1024LL * 1024;
std::wstring Number(IWbemClassObject *object, const wchar_t *key) {
    auto value = WmiInteger(object, key);
    return value ? std::to_wstring(*value) : L"?";
}
} // namespace

TaskOutcome Performance(TaskContext &c) {
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (!GlobalMemoryStatusEx(&mem))
        return TaskOutcome::Failed("RAM ERROR");
    c.Finding(std::format(L"RAM {}% USED / {} MB FREE", mem.dwMemoryLoad, mem.ullAvailPhys / mib));
    SYSTEM_POWER_STATUS power{};
    if (GetSystemPowerStatus(&power) && power.ACLineStatus <= 1)
        c.Finding(power.ACLineStatus ? L"AC POWER" : L"BATTERY POWER");
    const WmiConnection wmi(L"ROOT\\CIMV2");
    auto list = wmi.Query(L"SELECT Name,WorkingSetPrivate,PercentProcessorTime,IODataBytesPersec,IDProcess FROM "
                          L"Win32_PerfFormattedData_PerfProc_Process");
    std::erase_if(list, [](const auto &p) { return !WmiInteger(p.Get(), L"IDProcess").value_or(0); });
    if (list.empty())
        return TaskOutcome::Warning("NO COUNTERS");
    for (const auto key : {L"WorkingSetPrivate", L"PercentProcessorTime", L"IODataBytesPersec"}) {
        if (c.IsCancelled())
            return TaskOutcome::Cancelled();
        const std::wstring_view field(key);
        const bool ram = field == L"WorkingSetPrivate";
        const bool cpu = field == L"PercentProcessorTime";
        std::vector<std::pair<std::int64_t, std::wstring>> ranked;
        for (const auto &item : list) {
            if (auto v = WmiInteger(item.Get(), key))
                ranked.emplace_back(*v, WmiString(item.Get(), L"Name"));
        }
        std::ranges::sort(ranked, std::greater{});
        size_t shown = 0;
        for (const auto &[value, name] : ranked) {
            if (++shown > 5)
                break;
            c.Finding(std::format(L"{} {} {}{}",
                                  ram   ? L"RAM"
                                  : cpu ? L"CPU"
                                        : L"IO",
                                  name.substr(0, 19),
                                  ram   ? value / mib
                                  : cpu ? value / std::max<DWORD>(1, GetActiveProcessorCount(ALL_PROCESSOR_GROUPS))
                                        : value / 1024,
                                  ram   ? L" MB"
                                  : cpu ? L"%"
                                        : L" KB/S"));
        }
    }
    return mem.dwMemoryLoad >= 90 ? TaskOutcome::Warning("RAM PRESSURE")
                                  : TaskOutcome::Ok(std::format("RAM {}%", mem.dwMemoryLoad));
}

TaskOutcome Startup(TaskContext &c) {
    const WmiConnection wmi(L"ROOT\\CIMV2");
    if (!wmi.IsConnected())
        return TaskOutcome::Failed("WMI ERROR");
    auto entries = wmi.Query(L"SELECT Name FROM Win32_StartupCommand");
    c.Finding(std::format(L"UPTIME {} MIN / {} STARTUP ITEMS", GetTickCount64() / 60000, entries.size()));
    for (auto &item : entries)
        c.Finding(L"STARTUP " + WmiString(item.Get(), L"Name"));
    try {
        const auto boot = QueryEvents(L"Microsoft-Windows-Diagnostics-Performance/Operational", L"*[System[EventID=100]]", 1);
        if (!boot.empty())
            c.Log(boot.front().message);
        else
            c.Finding(L"BOOT DURATION UNAVAILABLE");
    } catch (const std::exception &) {
        c.Finding(L"BOOT LOG UNAVAILABLE");
    }
    return TaskOutcome::Ok(std::format("{} START ITEMS", entries.size()));
}

TaskOutcome Volumes(TaskContext &c) {
    int low = 0, read = 0, missed = 0;
    for (wchar_t letter = L'A'; letter <= L'Z'; ++letter) {
        if (c.IsCancelled())
            return TaskOutcome::Cancelled();
        std::wstring root = L"A:\\";
        root[0] = letter;
        if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED)
            continue;
        ULARGE_INTEGER total{}, free{};
        if (!GetDiskFreeSpaceExW(root.c_str(), &free, &total, nullptr) || !total.QuadPart) {
            ++missed;
            continue;
        }
        ++read;
        if (free.QuadPart < total.QuadPart / 10)
            ++low;
        auto device = std::wstring(L"\\\\.\\") + root.substr(0, 2);
        UniqueHandle file(CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
        STORAGE_PROPERTY_QUERY q{};
        q.PropertyId = StorageDeviceTrimProperty;
        DEVICE_TRIM_DESCRIPTOR trim{};
        DWORD used = 0;
        auto support =
            file && DeviceIoControl(file.Get(), IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), &trim, sizeof(trim), &used, nullptr)
                ? (trim.TrimEnabled ? L"YES" : L"NO")
                : L"?";
        c.Finding(std::format(L"{}: {} / {} GB FREE  TRIM {}", letter, free.QuadPart >> 30, total.QuadPart >> 30, support));
    }
    if (!read)
        return TaskOutcome::Failed("NO VOLUMES");
    if (missed)
        return TaskOutcome::Warning("PARTIAL");
    return low ? TaskOutcome::Warning("LOW SPACE") : TaskOutcome::Ok(std::format("{} VOLUMES", read));
}

TaskOutcome LinkCheck(TaskContext &c) {
    const WmiConnection wmi(L"ROOT\\CIMV2");
    const auto nics = wmi.Query(L"SELECT Description,DHCPEnabled FROM Win32_NetworkAdapterConfiguration WHERE IPEnabled=TRUE");
    for (const auto &n : nics)
        c.Finding(std::format(L"DHCP {} {}", WmiInteger(n.Get(), L"DHCPEnabled").value_or(0) ? L"ON" : L"OFF",
                              WmiString(n.Get(), L"Description")));
    WINHTTP_PROXY_INFO proxy{};
    if (WinHttpGetDefaultProxyConfiguration(&proxy)) {
        c.Finding(proxy.dwAccessType == WINHTTP_ACCESS_TYPE_NAMED_PROXY ? L"WINHTTP PROXY SET" : L"NO FIXED WINHTTP PROXY");
        GlobalFree(proxy.lpszProxy);
        GlobalFree(proxy.lpszProxyBypass);
    }
    DWORD negotiated{};
    HANDLE wlan{};
    if (WlanOpenHandle(2, nullptr, &negotiated, &wlan) == ERROR_SUCCESS) {
        WLAN_INTERFACE_INFO_LIST *interfaces = nullptr;
        if (WlanEnumInterfaces(wlan, nullptr, &interfaces) == ERROR_SUCCESS) {
            for (DWORD i = 0; i < interfaces->dwNumberOfItems; ++i) {
                auto &item = interfaces->InterfaceInfo[i];
                DWORD size = 0;
                void *data = nullptr;
                if (item.isState == wlan_interface_state_connected &&
                    WlanQueryInterface(wlan, &item.InterfaceGuid, wlan_intf_opcode_current_connection, nullptr, &size, &data,
                                       nullptr) == ERROR_SUCCESS) {
                    const auto info = static_cast<WLAN_CONNECTION_ATTRIBUTES *>(data);
                    c.Finding(std::format(L"WI-FI SIGNAL {}%", info->wlanAssociationAttributes.wlanSignalQuality));
                    WlanFreeMemory(data);
                }
            }
            WlanFreeMemory(interfaces);
        }
        WlanCloseHandle(wlan, nullptr);
    }
    ULONG bytes = 0;
    GetNetworkParams(nullptr, &bytes);
    if (bytes && bytes <= 1024 * 1024) {
        std::vector<BYTE> buf(bytes);
        auto *fixed = reinterpret_cast<FIXED_INFO *>(buf.data());
        if (GetNetworkParams(fixed, &bytes) == ERROR_SUCCESS)
            c.Finding(fixed->DnsServerList.IpAddress.String[0] ? L"IPV4 DNS CONFIGURED" : L"NO IPV4 DNS");
    }
    if (nics.empty())
        return TaskOutcome::Warning("NO ADAPTER");
    return c.IsOnline() ? TaskOutcome::Ok("ONLINE") : TaskOutcome::Warning("PROBE FAILED");
}

TaskOutcome Gateway(TaskContext &c) {
    ULONG bytes{};
    GetIpForwardTable(nullptr, &bytes, FALSE);
    if (!bytes || bytes > 16 * 1024 * 1024)
        return TaskOutcome::Warning("NO ROUTE");
    std::vector<BYTE> buffer(bytes);
    auto *table = reinterpret_cast<MIB_IPFORWARDTABLE *>(buffer.data());
    if (GetIpForwardTable(table, &bytes, FALSE) != NO_ERROR)
        return TaskOutcome::Failed("ROUTE ERROR");
    DWORD gateway = 0, metric = MAXDWORD;
    for (DWORD i = 0; i < table->dwNumEntries; ++i) {
        const auto &r = table->table[i];
        if (!r.dwForwardDest && !r.dwForwardMask && r.dwForwardNextHop && r.dwForwardMetric1 < metric) {
            metric = r.dwForwardMetric1;
            gateway = r.dwForwardNextHop;
        }
    }
    if (!gateway)
        return TaskOutcome::Warning("NO GATEWAY");
    HANDLE echo = IcmpCreateFile();
    if (echo == INVALID_HANDLE_VALUE)
        return TaskOutcome::Failed("PING ERROR");
    int replies = 0, total = 0, previous = 0, delta = 0;
    for (int i = 0; i < 6 && !c.IsCancelled(); ++i) {
        alignas(ICMP_ECHO_REPLY) BYTE response[512]{};
        char data[] = "KanonFix";
        if (IcmpSendEcho(echo, gateway, data, sizeof(data), nullptr, response, sizeof(response), 800)) {
            auto *reply = reinterpret_cast<ICMP_ECHO_REPLY *>(response);
            if (reply->Status == IP_SUCCESS) {
                const int ms = static_cast<int>(reply->RoundTripTime);
                if (replies++)
                    delta += std::abs(ms - previous);
                previous = ms;
                total += ms;
            }
        }
        c.SetProgress((i + 1) * 100 / 6);
        WaitForSingleObject(c.CancelEvent(), 200);
    }
    IcmpCloseHandle(echo);
    if (c.IsCancelled())
        return TaskOutcome::Cancelled();
    if (!replies)
        return TaskOutcome::Warning("NO ECHO");
    c.Finding(std::format(L"GATEWAY {} MS / LOSS {}%", total / replies, (6 - replies) * 100 / 6));
    if (replies > 1)
        c.Finding(std::format(L"MEAN DELTA {} MS", delta / (replies - 1)));
    return replies == 6 ? TaskOutcome::Ok("6/6 REPLIES") : TaskOutcome::Warning("ECHO LOSS");
}

TaskOutcome UpdatesCheck(TaskContext &c) {
    const auto errors = servicing::RecentIssues();
    std::set<DWORD> explained;
    bool repeatedSource = false;
    for (const auto& issue : errors) {
        c.Finding(std::format(L"{} x{} {}", issue.event.time, issue.attempts, issue.event.message));
        if (explained.insert(issue.code).second) c.Explain(servicing::Error(issue.code));
        repeatedSource |= issue.code == 0x800F081F && issue.attempts > 1;
    }
    if (repeatedSource) {
        c.Explain({"REPEATED 0x800F081F", "FIX > WU FIX", "If DISM already ran, use Windows 11 Recovery. Choose Reinstall now, never Reset PC.",
                   L"لو سبق تشغيل الإصلاح، اختر إعادة التثبيت من استرداد ويندوز ١١. تجنب إعادة ضبط الكمبيوتر."});
        return TaskOutcome::Warning("USE WU FIX");
    }
    return errors.empty() ? TaskOutcome::Ok("NO FAILURES") : TaskOutcome::Warning(std::format("{} OPEN 30D", errors.size()));
}

TaskOutcome SpacePreview(TaskContext &c) {
    auto bytes = FolderSize(paths::WindowsDirectory() / L"Temp");
    c.Finding(L"WINDOWS TEMP TOTAL " + text::Widen(text::FormatBytes(bytes)));
    UserImpersonation user;
    if (!user.IsActive())
        return TaskOutcome::Warning("NO USER");
    auto local = FolderSize(paths::LocalAppData() / L"Temp");
    c.Finding(L"USER TEMP TOTAL " + text::Widen(text::FormatBytes(local)));
    c.Finding(L"INCLUDES RECENT AND LOCKED FILES");
    return TaskOutcome::Ok(text::FormatBytes(bytes + local));
}

namespace {
TaskOutcome RestartService(TaskContext &c, const wchar_t *name) {
    c.Log(std::wstring(L"Restarting ") + name);
    services::PauseGroup group;
    if (!group.Pause(name))
        return TaskOutcome::Failed("STOP FAILED");
    if (!group.Resume() || !services::Start(name))
        return TaskOutcome::Failed("START FAILED");
    return TaskOutcome::Ok("RUNNING");
}
} // namespace
TaskOutcome AudioFix(TaskContext &c) {
    return RestartService(c, L"Audiosrv");
}
TaskOutcome PrintFix(TaskContext &c) {
    return RestartService(c, L"Spooler");
}
TaskOutcome SearchFix(TaskContext &c) {
    return RestartService(c, L"WSearch");
}
TaskOutcome BluetoothFix(TaskContext &c) {
    return RestartService(c, L"bthserv");
}
TaskOutcome FontFix(TaskContext &c) {
    return RestartService(c, L"FontCache");
}

TaskOutcome StoreFix(TaskContext &c) {
    auto token = UnelevatedUserToken();
    if (!token)
        return TaskOutcome::Skipped("NO USER");
    auto app = paths::SystemDirectory() / L"WSReset.exe";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessWithTokenW(token.Get(), 0, app.c_str(), nullptr, 0, nullptr, nullptr, &startup, &pi))
        return TaskOutcome::Failed("STORE ERROR");
    UniqueHandle thread(pi.hThread), process(pi.hProcess);
    const HANDLE waits[] = {process.Get(), c.CancelEvent()};
    if (WaitForMultipleObjects(2, waits, FALSE, 120000) != WAIT_OBJECT_0)
        return TaskOutcome::Warning("CHECK STORE");
    DWORD code = 1;
    return GetExitCodeProcess(process.Get(), &code) && !code ? TaskOutcome::Ok("RESET DONE") : TaskOutcome::Failed("STORE ERROR");
}

TaskOutcome UsbCheck(TaskContext &c) {
    const WmiConnection wmi(L"ROOT\\CIMV2");
    auto devices = wmi.Query(L"SELECT Name,ConfigManagerErrorCode FROM Win32_PnPEntity WHERE PNPClass='USB'");
    int errors = 0;
    for (const auto &item : devices) {
        auto code = Number(item.Get(), L"ConfigManagerErrorCode");
        if (code != L"0")
            ++errors;
        c.Finding(L"USB CODE " + code + L" " + WmiString(item.Get(), L"Name"));
    }
    if (devices.empty())
        return TaskOutcome::Warning("NO USB");
    return errors ? TaskOutcome::Warning("CHECK USB") : TaskOutcome::Ok(std::format("{} DEVICES", devices.size()));
}
} // namespace kf::tasks
