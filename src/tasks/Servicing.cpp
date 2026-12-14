#include "tasks/Servicing.h"
#include "platform/EventLog.h"
#include <format>
#include <cwchar>
#include <map>

namespace kf::servicing {

DWORD Code(std::wstring_view value, std::wstring_view message)
{
    if (value.empty()) {
        auto pos = message.find(L"0x");
        if (pos == message.npos) pos = message.find(L"0X");
        if (pos == message.npos) return 0;
        value = message.substr(pos, 10);
    }
    std::wstring token(value);
    wchar_t* end = nullptr;
    auto code = wcstoul(token.c_str(), &end, 0);
    return end == token.c_str() + token.size() ? code : 0;
}

std::vector<UpdateIssue> Unresolved(const std::vector<EventEntry>& newestFirst)
{
    // The first result for a GUID wins. Only count consecutive failures with the same HRESULT.
    std::map<std::wstring, size_t> open;
    std::vector<UpdateIssue> issues;
    for (const auto& e : newestFirst) {
        if (e.id != 19 && e.id != 20) continue;
        const auto code = Code(e.firstValue, e.message);
        if (!e.updateId.empty()) {
            auto [it, fresh] = open.emplace(e.updateId, issues.size());
            if (e.id == 19) it->second = SIZE_MAX;
            else if (!fresh && it->second != SIZE_MAX) {
                auto& prior = issues[it->second];
                if (prior.code == code) ++prior.attempts;
                else it->second = SIZE_MAX;
            }
            if (!fresh) continue;
        }
        if (e.id == 20) issues.push_back({e, code, 1});
    }
    return issues;
}

std::vector<UpdateIssue> RecentIssues()
{
    return Unresolved(QueryEvents(L"System",
        L"*[System[Provider[@Name='Microsoft-Windows-WindowsUpdateClient'] and (EventID=19 or EventID=20) and "
        L"TimeCreated[timediff(@SystemTime)<=2592000000]]]", 500));
}

Guide Error(DWORD code)
{
    const auto id = code ? std::format("0x{:08X}", code) : std::string("UNKNOWN CODE");
    switch (code) {
    case 0x800F081F:
        return {id, "SOURCE FILES MISSING", "Missing repair files. Open FIX > WU FIX for Recovery or matching Windows media.",
                L"ملفات الإصلاح غير متاحة. افتح إصلاح التحديثات من صفحة الإصلاح للاسترداد أو استخدام نسخة مطابقة."};
    case 0x80070070:
        return {id, "LOW DISK SPACE", "Free space on the Windows drive, then retry Windows Update.",
                L"المساحة غير كافية. وفر مساحة على قرص ويندوز ثم أعد التحديث."};
    case 0x80072EFD: case 0x80072EE2: case 0x8024402C:
        return {id, "CONNECTION FAILED", "Check network and proxy settings, then retry Windows Update.",
                L"تعذر الاتصال بخدمة التحديث. راجع الشبكة وإعدادات البروكسي ثم أعد المحاولة."};
    case 0x80240016:
        return {id, "INSTALLATION BLOCKED", "Wait for setup to finish. Restart if Windows requests it, then retry.",
                L"التثبيت مشغول أو يحتاج إعادة تشغيل. انتظر انتهاء التثبيت وأعد التشغيل إذا طلب ويندوز."};
    default:
        return {id, "WINDOWS UPDATE / DISM", "Check the error in Update history and the run log before retrying.",
                L"راجع تفاصيل الخطأ في سجل التحديثات وتقرير البرنامج قبل إعادة المحاولة."};
    }
}

State Inspect()
{
    bool unknown = false;
    for (auto path : {LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Component Based Servicing\RebootPending)",
                      LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\WindowsUpdate\Auto Update\RebootRequired)"}) {
        HKEY key{};
        const auto rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ | KEY_WOW64_64KEY, &key);
        if (rc == ERROR_SUCCESS) {
            RegCloseKey(key);
            return State::Restart;
        }
        if (rc != ERROR_FILE_NOT_FOUND && rc != ERROR_PATH_NOT_FOUND) unknown = true;
    }
    return unknown ? State::Unknown : State::Idle;
}

std::optional<TaskOutcome> Guard(TaskContext& context, State state)
{
    if (context.IsCancelled()) return TaskOutcome::Cancelled();
    if (state != State::Restart) return {};
    context.Explain({"RESTART PENDING", "WINSXS DEFERRED",
                     "Finish Windows Update and restart before cleaning the component store.",
                     L"أكمل تحديث ويندوز وأعد التشغيل قبل تنظيف مخزن المكونات."});
    context.FlushLog();
    auto result = TaskOutcome::Skipped("RESTART PENDING");
    result.restartRequired = true;
    return result;
}
}
