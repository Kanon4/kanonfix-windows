#include "platform/UserSession.h"

#include <TlHelp32.h>

#include <memory>
#include <vector>

namespace kf {

namespace {

std::vector<BYTE> TokenData(HANDLE token, TOKEN_INFORMATION_CLASS type)
{
    DWORD size = 0;
    GetTokenInformation(token, type, nullptr, 0, &size);
    std::vector<BYTE> data(size);
    if (size == 0 || !GetTokenInformation(token, type, data.data(), size, &size)) {
        return {};
    }
    return data;
}

bool IsElevated(HANDLE token)
{
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    return !GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size) || elevation.TokenIsElevated != 0;
}

bool IsSameUser(HANDLE first, HANDLE second)
{
    const std::vector<BYTE> a = TokenData(first, TokenUser);
    const std::vector<BYTE> b = TokenData(second, TokenUser);
    return !a.empty() && !b.empty() &&
           EqualSid(reinterpret_cast<const TOKEN_USER*>(a.data())->User.Sid, reinterpret_cast<const TOKEN_USER*>(b.data())->User.Sid);
}

UniqueHandle UserTokenOf(DWORD processId, HANDLE self)
{
    const UniqueHandle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
    UniqueHandle token;
    if (!process || !OpenProcessToken(process.Get(), TOKEN_DUPLICATE | TOKEN_QUERY, token.Put())) {
        return {};
    }
    if (!IsSameUser(token.Get(), self) || IsElevated(token.Get())) {
        return {};
    }
    UniqueHandle primary;
    constexpr DWORD access = TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_IMPERSONATE | TOKEN_ASSIGN_PRIMARY | TOKEN_ADJUST_DEFAULT |
                             TOKEN_ADJUST_SESSIONID;
    if (!DuplicateTokenEx(token.Get(), access, nullptr, SecurityImpersonation, TokenPrimary, primary.Put())) {
        return {};
    }
    return primary;
}

std::vector<DWORD> SessionProcesses(const wchar_t* name)
{
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    std::vector<DWORD> found;
    const UniqueHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snapshot) {
        return found;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot.Get(), &entry); more; more = Process32NextW(snapshot.Get(), &entry)) {
        DWORD processSession = 0;
        if (_wcsicmp(entry.szExeFile, name) == 0 && ProcessIdToSessionId(entry.th32ProcessID, &processSession) &&
            processSession == session) {
            found.push_back(entry.th32ProcessID);
        }
    }
    return found;
}

}

UniqueHandle UnelevatedUserToken()
{
    UniqueHandle self;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, self.Put())) {
        return {};
    }

    std::vector<DWORD> candidates;
    DWORD shell = 0;
    if (const HWND window = GetShellWindow(); window && GetWindowThreadProcessId(window, &shell)) {
        candidates.push_back(shell);
    }
    for (const wchar_t* name : {L"explorer.exe", L"sihost.exe"}) {
        const std::vector<DWORD> found = SessionProcesses(name);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }

    for (const DWORD processId : candidates) {
        if (UniqueHandle token = UserTokenOf(processId, self.Get())) {
            return token;
        }
    }
    return {};
}

UserImpersonation::UserImpersonation()
{
    const UniqueHandle primary = UnelevatedUserToken();
    UniqueHandle impersonation;
    if (!primary || !DuplicateTokenEx(primary.Get(), TOKEN_IMPERSONATE | TOKEN_QUERY, nullptr, SecurityImpersonation,
                                      TokenImpersonation, impersonation.Put())) {
        return;
    }
    active_ = SetThreadToken(nullptr, impersonation.Get()) != FALSE;
}

UserImpersonation::~UserImpersonation()
{
    if (active_) {
        RevertToSelf();
    }
}

}
