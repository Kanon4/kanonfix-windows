#include "tasks/Tasks.h"
#include "tasks/ToolSupport.h"
#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/UserSession.h"
#include "platform/Text.h"
#include "platform/Wmi.h"
#include <bcrypt.h>
#include <DbgHelp.h>
#include <algorithm>
#include <array>
#include <format>
#include <map>
#include <optional>

namespace kf::tasks {
namespace {
using Digest = std::array<BYTE, 32>;
constexpr ULONGLONG mb = 1024 * 1024;

// Hash only equal-size candidates. Never change or open a file for writing.
std::optional<Digest> HashFile(const std::filesystem::path &path, TaskContext &c, ULONGLONG &budget) {
    UniqueHandle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    FILE_ATTRIBUTE_TAG_INFO tag{};
    if (!file || !GetFileInformationByHandleEx(file.Get(), FileAttributeTagInfo, &tag, sizeof(tag)) ||
        (tag.FileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE)))
        return {};
    BCRYPT_HASH_HANDLE hash{};
    if (!BCRYPT_SUCCESS(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0)))
        return {};
    std::array<BYTE, 65536> buffer;
    DWORD bytes{};
    std::optional<Digest> result;
    while (!c.IsCancelled() && ReadFile(file.Get(), buffer.data(), static_cast<DWORD>(buffer.size()), &bytes, nullptr)) {
        if (!bytes) {
            Digest digest{};
            if (BCRYPT_SUCCESS(BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0)))
                result = digest;
            break;
        }
        if (bytes > budget)
            break;
        budget -= bytes;
        if (!BCRYPT_SUCCESS(BCryptHashData(hash, buffer.data(), bytes, 0)))
            break;
    }
    BCryptDestroyHash(hash);
    return result;
}

template <class T> bool ReadAt(HANDLE file, DWORD offset, T &out) {
    LARGE_INTEGER target{};
    target.QuadPart = offset;
    DWORD got{};
    return SetFilePointerEx(file, target, nullptr, FILE_BEGIN) && ReadFile(file, &out, sizeof(out), &got, nullptr) &&
           got == sizeof(out);
}
} // namespace

TaskOutcome Downloads(TaskContext &c) {
    UserImpersonation user;
    if (!user.IsActive())
        return TaskOutcome::Skipped("NO USER");
    const auto folder = paths::Downloads();
    if (GetDriveTypeW(folder.root_path().c_str()) != DRIVE_FIXED ||
        (GetFileAttributesW(folder.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
        return TaskOutcome::Skipped("NOT LOCAL");
    std::map<ULONGLONG, std::vector<std::filesystem::path>, std::greater<>> sizes;
    int files = 0, large = 0, duplicates = 0;
    bool partial = false;
    for (const auto &entry : std::filesystem::directory_iterator(folder)) {
        if (c.IsCancelled())
            return TaskOutcome::Cancelled();
        if (++files > 4096) {
            partial = true;
            break;
        }
        const DWORD flags = GetFileAttributesW(entry.path().c_str());
        if (flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE))
            continue;
        const auto bytes = entry.file_size();
        if (bytes)
            sizes[bytes].push_back(entry.path());
    }
    ULONGLONG budget = 1024 * mb;
    for (const auto &[bytes, paths] : sizes) {
        std::map<Digest, std::wstring> seen;
        for (const auto &path : paths) {
            if (c.IsCancelled())
                return TaskOutcome::Cancelled();
            auto name = path.filename().wstring();
            if (bytes >= 100 * mb && ++large <= 20)
                c.Finding(std::format(L"{} MB {}", bytes / mb, name));
            if (paths.size() < 2)
                continue;
            if (bytes > budget) {
                partial = true;
                continue;
            }
            const auto digest = HashFile(path, c, budget);
            if (!digest) {
                partial = true;
                continue;
            }
            auto [it, fresh] = seen.emplace(*digest, name);
            if (!fresh) {
                c.Finding(L"MATCH " + it->second + L" / " + name);
                ++duplicates;
            }
        }
    }
    c.Finding(std::format(L"{} LARGE / {} MATCHES", large, duplicates));
    return partial ? TaskOutcome::Warning("PARTIAL SCAN") : TaskOutcome::Ok(std::format("{} MATCHES", duplicates));
}

bool ReadKernelDump(HANDLE file, KernelDump& dump)
{
    std::array<char, 8> signature{};
    if (!ReadAt(file, 0, signature)) return false;
    const std::string_view magic(signature.data(), signature.size());
    if (magic == "PAGEDU64")
        return ReadAt(file, 0x38, dump.code) && ReadAt(file, 0x40, dump.parameters);
    if (magic != "PAGEDUMP") return false;
    std::array<DWORD, 4> parameters{};
    if (!ReadAt(file, 0x28, dump.code) || !ReadAt(file, 0x2C, parameters)) return false;
    std::ranges::copy(parameters, dump.parameters.begin());
    return true;
}

TaskOutcome Dumps(TaskContext &c) {
    const auto path = paths::WindowsDirectory() / L"Minidump";
    if (!paths::Exists(path))
        return TaskOutcome::Skipped("NO FOLDER");
    if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
        return TaskOutcome::Skipped("LINK");
    unsigned count = 0, parsed = 0;
    for (const auto &entry : std::filesystem::directory_iterator(path)) {
        if (c.IsCancelled())
            return TaskOutcome::Cancelled();
        if (!text::EndsWithInsensitive(entry.path().wstring(), L".dmp"))
            continue;
        if (++count > 100)
            return TaskOutcome::Warning("SCAN LIMIT");
        UniqueHandle file(CreateFileW(entry.path().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        KernelDump kernel;
        if (file && ReadKernelDump(file.Get(), kernel)) {
            const auto& p = kernel.parameters;
            c.Finding(std::format(L"BUGCHECK 0x{:08X} 0x{:X} 0x{:X} 0x{:X} 0x{:X} {}",
                                  kernel.code, p[0], p[1], p[2], p[3], entry.path().filename().wstring()));
            ++parsed;
            continue;
        }
        MINIDUMP_HEADER header{};
        if (!file || !ReadAt(file.Get(), 0, header) || header.Signature != MINIDUMP_SIGNATURE || header.NumberOfStreams > 512 ||
            header.StreamDirectoryRva > 64 * mb)
            continue;
        for (DWORD i = 0; i < header.NumberOfStreams; ++i) {
            MINIDUMP_DIRECTORY item{};
            if (!ReadAt(file.Get(), header.StreamDirectoryRva + i * static_cast<DWORD>(sizeof(item)), item))
                break;
            if (item.StreamType != ExceptionStream)
                continue;
            MINIDUMP_EXCEPTION_STREAM exception{};
            if (item.Location.DataSize >= sizeof(exception) && ReadAt(file.Get(), item.Location.Rva, exception)) {
                c.Finding(std::format(L"EXCEPTION 0X{:08X} {}", exception.ExceptionRecord.ExceptionCode,
                                      entry.path().filename().wstring()));
                ++parsed;
            }
            break;
        }
    }
    if (parsed < count) {
        c.Finding(L"USE BSOD FOR KERNEL STOP CODES");
        return TaskOutcome::Warning("PARTIAL DUMPS");
    }
    return TaskOutcome::Ok(std::format("{} DUMPS", parsed));
}

TaskOutcome PowerPlan(TaskContext &c) {
    auto r = RunTool(c, paths::SystemTool(L"powercfg.exe") + L" /getactivescheme");
    if (r.cancelled)
        return TaskOutcome::Cancelled();
    if (!r.started || r.exitCode)
        return TaskOutcome::Failed("POWER ERROR");
    auto start = r.output.find(L'(');
    if (start != std::wstring::npos)
        c.Finding(L"POWER " + r.output.substr(start, 64));
    return TaskOutcome::Ok("SEE LOG");
}

TaskOutcome Protection(TaskContext &c) {
    WmiConnection wmi(L"ROOT\\Microsoft\\Windows\\Defender");
    auto data = wmi.Query(L"SELECT AntivirusEnabled,RealTimeProtectionEnabled,AntivirusSignatureAge FROM MSFT_MpComputerStatus");
    if (data.empty())
        return TaskOutcome::Skipped("NO DEFENDER");
    auto *status = data.front().Get();
    auto age = WmiInteger(status, L"AntivirusSignatureAge");
    auto av = WmiInteger(status, L"AntivirusEnabled");
    auto rt = WmiInteger(status, L"RealTimeProtectionEnabled");
    if (!av || !rt || !age)
        return TaskOutcome::Warning("UNKNOWN");
    if (*age < 0 || *age >= 65535) {
        c.Finding(L"DEFENDER SIGNATURE AGE UNKNOWN");
        return TaskOutcome::Warning("CHECK DEFENDER");
    }
    c.Finding(std::format(L"DEFENDER SIGNATURE AGE {} DAYS", *age));
    if (!*av || !*rt)
        return TaskOutcome::Warning("CHECK DEFENDER");
    return *age > 7 ? TaskOutcome::Warning("UPDATE DEFS") : TaskOutcome::Ok("REAL TIME ON");
}

TaskOutcome BootState(TaskContext &c) {
    for (auto key : {LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Component Based Servicing\RebootPending)",
                     LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\WindowsUpdate\Auto Update\RebootRequired)"}) {
        HKEY handle{};
        auto result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ, &handle);
        if (result == ERROR_SUCCESS) {
            RegCloseKey(handle);
            c.Finding(L"WINDOWS REQUESTS A RESTART");
            return TaskOutcome::Warning("RESTART PC", true);
        }
        if (result != ERROR_FILE_NOT_FOUND && result != ERROR_PATH_NOT_FOUND)
            return TaskOutcome::Warning("UNKNOWN");
    }
    return TaskOutcome::Ok("NO WU FLAG");
}

TaskOutcome PatchHistory(TaskContext &c) {
    WmiConnection wmi(L"ROOT\\CIMV2");
    const auto updates = wmi.Query(L"SELECT HotFixID,InstalledOn FROM Win32_QuickFixEngineering");
    if (updates.empty())
        return TaskOutcome::Skipped("NO HISTORY");
    for (const auto &item : updates)
        c.Finding(WmiString(item.Get(), L"HotFixID") + L" " + WmiString(item.Get(), L"InstalledOn"));
    return TaskOutcome::Ok(std::format("{} HOTFIXES", updates.size()));
}

TaskOutcome ShellHealth(TaskContext &c) {
    if (!GetShellWindow())
        return TaskOutcome::Warning("NO SHELL");
    const auto taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!taskbar)
        return TaskOutcome::Warning("NO TASKBAR");
    DWORD_PTR reply{};
    if (!SendMessageTimeoutW(taskbar, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 2000, &reply))
        return TaskOutcome::Warning("NO RESPONSE");
    c.Finding(L"EXPLORER TASKBAR RESPONDS");
    return TaskOutcome::Ok("RESPONDING");
}
} // namespace kf::tasks
