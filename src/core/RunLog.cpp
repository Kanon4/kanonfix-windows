#include "core/RunLog.h"

#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/Text.h"

#include <Windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <format>
#include "core/TaskRunner.h"
#include "app/Version.h"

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

// Reports can contain file names, process names and network settings.
UniqueHandle PrivateFile(const std::filesystem::path& path)
{
    UniqueHandle token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, token.Put())) return {};
    DWORD bytes{};
    GetTokenInformation(token.Get(), TokenUser, nullptr, 0, &bytes);
    std::vector<BYTE> data(bytes);
    if (!bytes || !GetTokenInformation(token.Get(), TokenUser, data.data(), bytes, &bytes)) return {};
    LPWSTR sid{};
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid, &sid)) return {};
    const auto security = std::format(L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FR;;;{})", sid);
    LocalFree(sid);
    PSECURITY_DESCRIPTOR descriptor{};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(security.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) return {};
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
    UniqueHandle file(CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &attributes, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    LocalFree(descriptor);
    return file;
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
        const auto file = PrivateFile(path);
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

bool RunLog::Flush()
{
    const std::scoped_lock lock(mutex_);
    file_.flush();
    return file_.good();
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


namespace {
std::string Json(std::string_view s)
{
    std::string result = "\"";
    for (unsigned char ch : s) {
        if (ch == '"' || ch == '\\') result += '\\';
        if (ch < 32) result += std::format("\\u{:04x}", ch);
        else result += static_cast<char>(ch);
    }
    return result + "\"";
}

std::string Html(std::string_view s)
{
    std::string value;
    for (const char ch : s) {
        if (ch == '&') value += "&amp;";
        else if (ch == '<') value += "&lt;";
        else if (ch == '>') value += "&gt;";
        else value += ch;
    }
    return value;
}

bool Save(std::filesystem::path path, const wchar_t* extension, const std::string& data)
{
    path.replace_extension(extension);
    auto file = PrivateFile(path);
    DWORD written{};
    return file && WriteFile(file.Get(), data.data(), static_cast<DWORD>(data.size()), &written, nullptr) && written == data.size();
}
}

bool WriteReports(const std::filesystem::path& log, const RunSnapshot& run, std::span<const TaskDefinition> catalog)
{
    if (log.empty()) return false;
    const auto title = std::format("KanonFix {} / {}", KANONFIX_VERSION_TEXT, log.stem().string());
    std::string txt = title + "\r\n" + run.advice + "\r\n";
    std::string html = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
        "<meta http-equiv=Content-Security-Policy content=\"default-src 'none';style-src 'unsafe-inline'\">"
        "<title>KanonFix</title><style>body{background:#1d1d24;color:#fff8dc;font:16px/1.6 system-ui;margin:5% auto;padding:1em;max-width:54em}"
        "h1,th{color:#c4cfa1}table{width:100%;text-align:left;border-collapse:collapse}td,th{padding:.6em;border-bottom:1px solid #555562}"
        "p{color:#ffcc65}tr:hover{background:#383843}</style><h1>" + Html(title) + "</h1><p>" + Html(run.advice) + "</p>";
    auto totals = std::format("{} tasks / {} warnings / {} failed / {} skipped / {} ms / Restart: {}",
                              run.total, run.warnings, run.failures, run.skipped, run.elapsedMs, run.restartRequired ? "yes" : "no");
    txt += totals + "\r\n\r\n";
    html += Html(totals) + "<table><tr><th>Task<th>Status<th>Result<th>ms";
    std::string json = std::format(R"({{"version":"{}","elapsedMs":{},"restart":{},"advice":{},"tasks":[)",
                                    KANONFIX_VERSION_TEXT, run.elapsedMs, run.restartRequired, Json(run.advice));
    bool first = true;
    for (size_t i = 0; i < catalog.size(); ++i) {
        if (run.statuses[i] == TaskStatus::Idle) continue;
        auto label = catalog[i].info.label;
        auto status = StatusName(run.statuses[i]);
        const auto& result = run.summaries[i];
        if (!first) json += ',';
        first = false;
        json += std::format(R"({{"name":{},"status":{},"result":{},"automatic":{},"ms":{}}})",
                            Json(label), Json(status), Json(result), run.addedByRepair[i], run.durationMs[i]);
        txt += std::format("{:10} {:10} {:24} {} ms\r\n", label, status, result, run.durationMs[i]);
        html += std::format("<tr><td>{}<td>{}<td>{}<td>{}", Html(label), Html(status), Html(result), run.durationMs[i]);
    }
    json += "],\"findings\":[";
    html += "</table><h2>Details</h2>";
    first = true;
    for (const auto& line : run.findings) {
        txt += line + "\r\n";
        html += "<div>" + Html(line) + "</div>";
        if (!first) json += ',';
        first = false;
        json += Json(line);
    }
    json += "],\"guides\":[";
    first = true;
    for (const auto& guide : run.guides) {
        const auto ar = text::Narrow(guide.arabic);
        auto heading = guide.title + "  " + guide.detail;
        txt += "\r\n" + heading + "\r\n" + guide.english + "\r\n" + ar + "\r\n";
        html += "<h3>" + Html(heading) + "</h3><div>" + Html(guide.english) +
                "</div><p dir=rtl lang=ar>" + Html(ar) + "</p>";
        if (!first) json += ',';
        first = false;
        json += std::format(R"({{"title":{},"detail":{},"en":{},"ar":{}}})", Json(guide.title), Json(guide.detail), Json(guide.english), Json(ar));
    }
    return Save(log, L".txt", txt) && Save(log, L".json", json + "]}") && Save(log, L".html", html);
}
}
