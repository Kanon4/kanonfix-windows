#include "tasks/Servicing.h"
#include "platform/EventLog.h"
#include "platform/Handle.h"
#include <tlhelp32.h>
#include <wuapi.h>
#include <wrl/client.h>
#include <format>
#include <cwchar>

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

Guide Error(DWORD code)
{
    const auto id = code ? std::format("0x{:08X}", code) : std::string("UNKNOWN CODE");
    switch (code) {
    case 0x800F081F:
        return {id, "SOURCE FILES MISSING", "Windows needs repair files. Retry Windows Update. If it fails, use matching media.",
                L"ملفات الإصلاح غير متاحة. أعد محاولة التحديث. لو تكرر الخطأ استخدم وسيط إصلاح مطابق لنسخة ويندوز."};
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
    for (auto path : {LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Component Based Servicing\RebootPending)",
                      LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\WindowsUpdate\Auto Update\RebootRequired)"}) {
        HKEY key{};
        const auto rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ | KEY_WOW64_64KEY, &key);
        if (rc == ERROR_SUCCESS) {
            RegCloseKey(key);
            return State::Restart;
        }
        if (rc != ERROR_FILE_NOT_FOUND && rc != ERROR_PATH_NOT_FOUND) return State::Unknown;
    }
    Microsoft::WRL::ComPtr<IUpdateSession> session;
    Microsoft::WRL::ComPtr<IUpdateInstaller> installer;
    VARIANT_BOOL busy{};
    if (FAILED(CoCreateInstance(__uuidof(UpdateSession), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&session))) ||
        FAILED(session->CreateUpdateInstaller(&installer)) || FAILED(installer->get_IsBusy(&busy))) return State::Unknown;
    if (busy) return State::Installer;

    UniqueHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W item{};
    item.dwSize = sizeof(item);
    if (!snapshot || !Process32FirstW(snapshot.Get(), &item)) return State::Unknown;
    do {
        for (auto name : {L"dism.exe", L"DismHost.exe", L"TiWorker.exe", L"MoUsoCoreWorker.exe", L"sfc.exe"})
            if (_wcsicmp(item.szExeFile, name) == 0) return State::Worker;
    } while (Process32NextW(snapshot.Get(), &item));
    if (GetLastError() != ERROR_NO_MORE_FILES) return State::Unknown;

    try {
        const auto events = QueryEvents(L"System",
            L"*[System[Provider[@Name='Microsoft-Windows-WindowsUpdateClient'] and "
            L"(EventID=44 or EventID=43 or EventID=20) and TimeCreated[timediff(@SystemTime)<=3600000]]]", 1);
        return events.empty() ? State::Idle : State::Recent;
    } catch (...) {
        return State::Unknown;
    }
}

std::optional<TaskOutcome> Guard(TaskContext& context, State state)
{
    if (context.IsCancelled()) return TaskOutcome::Cancelled();
    if (state == State::Idle) return {};
    Guide guide{"UPDATE BUSY", "CLEANUP DEFERRED", "Windows may be servicing files. Wait for Windows Update to finish, then retry.",
                L"قد تكون صيانة ويندوز جارية. انتظر انتهاء التحديثات ثم أعد المحاولة."};
    switch (state) {
    case State::Unknown:
        guide = {"STATE UNKNOWN", "UPDATE CHECK UNAVAILABLE", "Cannot verify update status. Check Windows Update before retrying.",
                 L"تعذر التأكد من حالة التحديثات. راجع تحديثات ويندوز قبل إعادة المحاولة."};
        break;
    case State::Restart:
        guide = {"RESTART PENDING", "WINDOWS UPDATE", "Let updates finish. Save your work and restart when Windows asks.",
                 L"إعادة التشغيل معلقة. انتظر انتهاء التحديثات واحفظ عملك وأعد التشغيل عند طلب ويندوز."};
        break;
    case State::Recent:
        guide = {"RECENT UPDATE", "UPDATE IN THE LAST HOUR", "Check Update history. Retry after an hour without update activity.",
                 L"رُصد نشاط تحديث خلال آخر ساعة. راجع سجل التحديثات وأعد المحاولة بعد ساعة دون نشاط."};
        break;
    case State::Worker: guide.title = "WORKER PRESENT"; break;
    default: break;
    }
    context.Explain(guide);
    try {
        const auto errors = QueryEvents(L"System",
            L"*[System[Provider[@Name='Microsoft-Windows-WindowsUpdateClient'] and EventID=20 and "
            L"TimeCreated[timediff(@SystemTime)<=3600000]]]", 1);
        if (!errors.empty()) {
            const auto& entry = errors.front();
            context.Log(entry.time + L" " + entry.message);
            context.Explain(Error(Code(entry.firstValue, entry.message)));
        }
    } catch (...) {
        context.Log(L"Recent Windows Update errors unavailable");
    }
    context.FlushLog();
    return TaskOutcome::Skipped(guide.title);
}
}
