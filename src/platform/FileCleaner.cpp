#include "platform/FileCleaner.h"

#include "platform/Handle.h"

#include <Windows.h>
#include <winternl.h>

#include <string>
#include <vector>

namespace kf {

namespace {

// Every entry is opened relative to its already opened parent and never through a reparse point,
// so a folder swapped for a junction or link while cleaning cannot redirect a delete elsewhere.

constexpr ULONG kOpenOptions = FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_REPARSE_POINT | FILE_OPEN_FOR_BACKUP_INTENT;
constexpr ULONG kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

enum class Kind : ULONG { Folder = FILE_DIRECTORY_FILE, File = FILE_NON_DIRECTORY_FILE };

struct Entry {
    std::wstring name;
    DWORD attributes = 0;
    std::uint64_t created = 0;
    std::uint64_t written = 0;
    std::uint64_t size = 0;
};

bool IsReparsePoint(HANDLE handle) noexcept
{
    FILE_ATTRIBUTE_TAG_INFO info{};
    return !GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &info, sizeof(info)) ||
           (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

UniqueHandle OpenChild(HANDLE parent, const std::wstring& name, ACCESS_MASK access, Kind kind)
{
    UNICODE_STRING unicodeName{};
    unicodeName.Buffer = const_cast<PWSTR>(name.c_str());
    unicodeName.Length = static_cast<USHORT>(name.size() * sizeof(wchar_t));
    unicodeName.MaximumLength = unicodeName.Length;
    OBJECT_ATTRIBUTES attributes{};
    InitializeObjectAttributes(&attributes, &unicodeName, OBJ_CASE_INSENSITIVE, parent, nullptr);

    HANDLE raw = nullptr;
    IO_STATUS_BLOCK status{};
    const auto statusCode = NtCreateFile(&raw, access | FILE_READ_ATTRIBUTES | SYNCHRONIZE, &attributes, &status, nullptr, 0, kShareAll,
                                 FILE_OPEN, kOpenOptions | static_cast<ULONG>(kind), nullptr, 0);
    if (!NT_SUCCESS(statusCode)) {
        SetLastError(RtlNtStatusToDosError(statusCode));
        return {};
    }
    UniqueHandle handle(raw);
    if (IsReparsePoint(handle.Get())) {
        handle.Reset();
        SetLastError(ERROR_ACCESS_DENIED);
        return {};
    }
    return handle;
}

// Pin every ancestor. Opening only the final directory with OPEN_REPARSE_POINT
// would still permit a junction in the middle of the path.
UniqueHandle OpenRoot(const std::filesystem::path& folder, ACCESS_MASK access)
{
    const auto root = folder.root_path();
    if (!folder.is_absolute() || root.native().size() != 3 || root.native()[1] != L':' ||
        GetDriveTypeW(root.c_str()) != DRIVE_FIXED || folder.relative_path().empty()) {
        SetLastError(ERROR_INVALID_NAME);
        return {};
    }
    UniqueHandle current(CreateFileW(root.c_str(), FILE_TRAVERSE | FILE_READ_ATTRIBUTES, kShareAll, nullptr,
                                     OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!current || IsReparsePoint(current.Get())) return {};
    const auto relative = folder.relative_path();
    for (auto it = relative.begin(); it != relative.end(); ++it) {
        const auto& name = it->native();
        if (name.empty() || name == L"." || name == L".." || name.find(L':') != std::wstring::npos ||
            name.size() > 255) {
            SetLastError(ERROR_INVALID_NAME);
            return {};
        }
        const auto rights = std::next(it) == relative.end() ? access | FILE_LIST_DIRECTORY : FILE_TRAVERSE;
        auto next = OpenChild(current.Get(), name, rights, Kind::Folder);
        if (!next) {
            const auto error = GetLastError();
            current.Reset();
            SetLastError(error);
            return {};
        }
        current = std::move(next);
    }
    return current;
}

std::vector<Entry> ListFolder(HANDLE folder, CleanStats* stats = nullptr)
{
    std::vector<Entry> entries;
    std::vector<std::byte> buffer(64 * 1024);
    for (auto type = FileIdBothDirectoryRestartInfo;
         GetFileInformationByHandleEx(folder, type, buffer.data(), static_cast<DWORD>(buffer.size()));
         type = FileIdBothDirectoryInfo) {
        for (std::size_t offset = 0;;) {
            const auto* info = reinterpret_cast<const FILE_ID_BOTH_DIR_INFO*>(buffer.data() + offset);
            const std::wstring name(info->FileName, info->FileNameLength / sizeof(wchar_t));
            if (name != L"." && name != L"..") {
                entries.push_back({name, info->FileAttributes, static_cast<std::uint64_t>(info->CreationTime.QuadPart),
                                   static_cast<std::uint64_t>(info->LastWriteTime.QuadPart),
                                   static_cast<std::uint64_t>(info->EndOfFile.QuadPart)});
            }
            if (info->NextEntryOffset == 0) {
                break;
            }
            offset += info->NextEntryOffset;
        }
    }
    const DWORD error = GetLastError();
    if (stats && error != ERROR_NO_MORE_FILES) stats->RecordSkip(error);
    return entries;
}

bool DeleteOpened(HANDLE handle) noexcept
{
    FILE_DISPOSITION_INFO_EX disposition{FILE_DISPOSITION_FLAG_DELETE | FILE_DISPOSITION_FLAG_POSIX_SEMANTICS |
                                         FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE};
    if (SetFileInformationByHandle(handle, FileDispositionInfoEx, &disposition, sizeof(disposition))) {
        return true;
    }
    FILE_DISPOSITION_INFO legacy{TRUE};
    return SetFileInformationByHandle(handle, FileDispositionInfo, &legacy, sizeof(legacy)) != FALSE;
}

bool IsOldEnough(std::uint64_t time, std::chrono::hours minimumAge) noexcept
{
    if (minimumAge.count() == 0) {
        return true;
    }
    FILETIME nowTime{};
    GetSystemTimeAsFileTime(&nowTime);
    const std::uint64_t now = (static_cast<std::uint64_t>(nowTime.dwHighDateTime) << 32) | nowTime.dwLowDateTime;
    if (now < time) {
        return false;
    }
    constexpr std::uint64_t ticksPerSecond = 10'000'000;
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(minimumAge).count();
    return now - time >= static_cast<std::uint64_t>(seconds) * ticksPerSecond;
}

void CleanFolder(HANDLE folder, const CleanFilter& filter, CleanStats& stats, unsigned depth = 0)
{
    if (depth >= 96) { stats.RecordSkip(ERROR_DIRECTORY); return; }
    for (const Entry& entry : ListFolder(folder, &stats)) {
        if (filter.shouldStop && filter.shouldStop()) return;
        if (entry.attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            continue;
        }
        if (entry.attributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (const UniqueHandle child = OpenChild(folder, entry.name, FILE_LIST_DIRECTORY, Kind::Folder)) {
                CleanFolder(child.Get(), filter, stats, depth + 1);
            } else {
                stats.RecordSkip(GetLastError());
            }
            if (filter.shouldStop && filter.shouldStop()) return;
            if (IsOldEnough(entry.created, filter.minimumAge)) {
                if (const UniqueHandle child = OpenChild(folder, entry.name, DELETE, Kind::Folder)) {
                    DeleteOpened(child.Get());
                }
            }
            continue;
        }
        if ((filter.accepts && !filter.accepts(entry.name)) || !IsOldEnough(entry.written, filter.minimumAge)) {
            continue;
        }
        const UniqueHandle file = OpenChild(folder, entry.name, DELETE, Kind::File);
        if (file && DeleteOpened(file.Get())) {
            stats.bytesFreed += entry.size;
            ++stats.filesDeleted;
        } else {
            stats.RecordSkip(GetLastError());
        }
    }
}

std::uint64_t MeasureFolder(HANDLE folder, unsigned depth = 0)
{
    if (depth >= 96) return 0;
    std::uint64_t total = 0;
    for (const Entry& entry : ListFolder(folder)) {
        if (entry.attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            continue;
        }
        if (!(entry.attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            total += entry.size;
        } else if (const UniqueHandle child = OpenChild(folder, entry.name, FILE_LIST_DIRECTORY, Kind::Folder)) {
            total += MeasureFolder(child.Get(), depth + 1);
        }
    }
    return total;
}

}

void CleanStats::RecordSkip(std::uint32_t code) noexcept
{
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) return;
    ++filesSkipped;
    if (code == ERROR_SHARING_VIOLATION || code == ERROR_ACCESS_DENIED || code == ERROR_LOCK_VIOLATION) return;
    ++errors;
    if (!firstError) firstError = code;
}

CleanStats& CleanStats::operator+=(const CleanStats& other) noexcept
{
    bytesFreed += other.bytesFreed;
    filesDeleted += other.filesDeleted;
    filesSkipped += other.filesSkipped;
    errors += other.errors;
    if (!firstError) firstError = other.firstError;
    return *this;
}

CleanStats DeleteContents(const std::filesystem::path& folder, const CleanFilter& filter)
{
    CleanStats stats;
    if (const UniqueHandle root = OpenRoot(folder, 0)) {
        CleanFolder(root.Get(), filter, stats);
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND) {
        stats.RecordSkip(GetLastError());
    }
    return stats;
}

CleanStats DeleteSingleFile(const std::filesystem::path& file, std::chrono::hours minimumAge)
{
    CleanStats stats;
    const UniqueHandle parent = OpenRoot(file.parent_path(), 0);
    if (!parent) {
        stats.RecordSkip(GetLastError());
        return stats;
    }
    const UniqueHandle handle = OpenChild(parent.Get(), file.filename().wstring(), DELETE, Kind::File);
    if (!handle) {
        stats.RecordSkip(GetLastError());
        return stats;
    }
    if (minimumAge.count()) {
        FILE_BASIC_INFO basic{};
        if (!GetFileInformationByHandleEx(handle.Get(), FileBasicInfo, &basic, sizeof(basic))) {
            stats.RecordSkip(GetLastError());
            return stats;
        }
        if (!IsOldEnough(static_cast<std::uint64_t>(basic.LastWriteTime.QuadPart), minimumAge)) return stats;
    }
    FILE_STANDARD_INFO info{};
    GetFileInformationByHandleEx(handle.Get(), FileStandardInfo, &info, sizeof(info));
    if (DeleteOpened(handle.Get())) {
        stats.bytesFreed = static_cast<std::uint64_t>(info.EndOfFile.QuadPart);
        stats.filesDeleted = 1;
    } else {
        stats.RecordSkip(GetLastError());
    }
    return stats;
}

bool RemoveTree(const std::filesystem::path& folder)
{
    const UniqueHandle root = OpenRoot(folder, DELETE);
    if (!root) {
        return false;
    }
    CleanStats stats;
    CleanFolder(root.Get(), {}, stats);
    return DeleteOpened(root.Get());
}

std::uint64_t FolderSize(const std::filesystem::path& folder)
{
    const UniqueHandle root = OpenRoot(folder, 0);
    return root ? MeasureFolder(root.Get()) : 0;
}

}
