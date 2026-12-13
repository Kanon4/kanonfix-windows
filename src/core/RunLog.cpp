#include "core/RunLog.h"

#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/Text.h"

#include <Windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <format>

namespace kf {

namespace {

// SYSTEM and Administrators write the logs; everyone else may only read them. Without this a standard user
// could create the folder first and point the files this elevated program writes somewhere else.
constexpr wchar_t kLogFolderSecurity[] = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)";

UniqueHandle OpenFolder(const std::filesystem::path& folder, DWORD access)
{
    return UniqueHandle(CreateFileW(folder.c_str(), access | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
}

bool IsTrusted(HANDLE folder)
{
    FILE_ATTRIBUTE_TAG_INFO tag{};
    if (!GetFileInformationByHandleEx(folder, FileAttributeTagInfo, &tag, sizeof(tag)) ||
        (tag.FileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != FILE_ATTRIBUTE_DIRECTORY) {
        return false;
    }
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetSecurityInfo(folder, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &descriptor) !=
        ERROR_SUCCESS) {
        return false;
    }
    const bool trusted = IsWellKnownSid(owner, WinBuiltinAdministratorsSid) || IsWellKnownSid(owner, WinLocalSystemSid);
    LocalFree(descriptor);
    return trusted;
}

bool PrepareFolder(const std::filesystem::path& folder)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kLogFolderSecurity, SDDL_REVISION_1, &descriptor, nullptr)) {
        return false;
    }
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
    const bool created = CreateDirectoryW(folder.c_str(), &attributes) != FALSE;

    bool ready = created;
    if (!created && GetLastError() == ERROR_ALREADY_EXISTS) {
        const UniqueHandle handle = OpenFolder(folder, READ_CONTROL | WRITE_DAC);
        if (handle && IsTrusted(handle.Get())) {
            BOOL present = FALSE;
            BOOL defaulted = FALSE;
            PACL dacl = nullptr;
            GetSecurityDescriptorDacl(descriptor, &present, &dacl, &defaulted);
            ready = SetSecurityInfo(handle.Get(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                    nullptr, nullptr, dacl, nullptr) == ERROR_SUCCESS;
        } else {
            std::filesystem::path aside = folder;
            aside += std::format(L".untrusted-{}", GetTickCount64());
            ready = MoveFileExW(folder.c_str(), aside.c_str(), 0) && CreateDirectoryW(folder.c_str(), &attributes);
        }
    }
    LocalFree(descriptor);
    return ready;
}

std::filesystem::path NewLogPath()
{
    const std::filesystem::path root = paths::ProgramData() / L"KanonFix";
    const std::filesystem::path folder = root / L"Logs";
    if (!PrepareFolder(root) || !PrepareFolder(folder)) {
        return {};
    }

    SYSTEMTIME now{};
    GetLocalTime(&now);
    const std::wstring stamp = std::format(L"run-{:04}{:02}{:02}-{:02}{:02}{:02}", now.wYear, now.wMonth, now.wDay, now.wHour,
                                           now.wMinute, now.wSecond);
    for (int attempt = 0; attempt < 100; ++attempt) {
        const std::filesystem::path path = folder / (attempt == 0 ? stamp + L".log" : std::format(L"{}-{}.log", stamp, attempt));
        const UniqueHandle file(CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW,
                                            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (file) {
            return path;
        }
    }
    return {};
}

}

RunLog::RunLog() : path_(NewLogPath()), file_(path_, std::ios::binary | std::ios::app)
{
}

void RunLog::Write(std::wstring_view line)
{
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const std::string stamped =
        std::format("{:02}:{:02}:{:02}  {}\r\n", now.wHour, now.wMinute, now.wSecond, text::Narrow(line));

    const std::scoped_lock lock(mutex_);
    file_ << stamped;
    if (line.starts_with(L"Run ") || line.starts_with(L"[AUTO]")) file_.flush();
}

}
