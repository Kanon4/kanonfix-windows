#include "platform/Paths.h"

#include <Windows.h>
#include <KnownFolders.h>
#include <ShlObj.h>

namespace kf::paths {

namespace {

std::filesystem::path KnownFolder(const KNOWNFOLDERID& id)
{
    PWSTR raw = nullptr;
    std::filesystem::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw))) {
        result = raw;
    }
    CoTaskMemFree(raw);
    return result;
}

}

std::filesystem::path SystemDirectory()
{
    wchar_t buffer[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(buffer, MAX_PATH);
    return std::filesystem::path(std::wstring(buffer, length));
}

std::filesystem::path WindowsDirectory()
{
    wchar_t buffer[MAX_PATH]{};
    const UINT length = GetSystemWindowsDirectoryW(buffer, MAX_PATH);
    return std::filesystem::path(std::wstring(buffer, length));
}

std::filesystem::path TempDirectory()
{
    wchar_t buffer[MAX_PATH + 1]{};
    DWORD length = GetTempPathW(MAX_PATH + 1, buffer);
    while (length > 3 && buffer[length - 1] == L'\\') {
        --length;
    }
    return std::filesystem::path(std::wstring(buffer, length));
}

std::filesystem::path LocalAppData()
{
    return KnownFolder(FOLDERID_LocalAppData);
}

std::filesystem::path ProgramData()
{
    return KnownFolder(FOLDERID_ProgramData);
}

std::filesystem::path ProgramFiles()
{
    return KnownFolder(FOLDERID_ProgramFiles);
}

std::filesystem::path Desktop()
{
    return KnownFolder(FOLDERID_Desktop);
}

std::wstring SystemDrive()
{
    return WindowsDirectory().root_name().wstring();
}

std::wstring Quoted(const std::filesystem::path& path)
{
    return L"\"" + path.wstring() + L"\"";
}

std::wstring SystemTool(std::wstring_view executable)
{
    return Quoted(SystemDirectory() / executable);
}

bool Exists(const std::filesystem::path& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

}
