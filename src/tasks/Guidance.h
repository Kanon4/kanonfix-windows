#pragma once
#include "core/Task.h"
#include <algorithm>
#include <climits>
#include <format>
#include <optional>

namespace kf::guide {
struct StopName { unsigned code; std::string_view name; };
inline constexpr StopName codes[] = {
#include "BugCodes.inc"
};

inline std::string_view Name(unsigned code)
{
    auto it = std::ranges::lower_bound(codes, code, {}, &StopName::code);
    return it != std::end(codes) && it->code == code ? it->name : std::string_view{};
}

inline std::optional<unsigned> Parse(std::wstring_view text, bool decimal = false)
{
    if (!decimal) {
        auto pos = text.find_first_of(L"xX");
        while (pos != text.npos && (!pos || text[pos-1] != L'0')) pos = text.find_first_of(L"xX", pos+1);
        if (pos == text.npos) return {};
        text.remove_prefix(pos+1);
    }
    unsigned value = 0;
    const unsigned base = decimal ? 10 : 16;
    size_t n = 0;
    for (auto ch : text) {
        unsigned digit = ch >= L'0' && ch <= L'9' ? ch-L'0' : ch >= L'a' && ch <= L'f' ? ch-L'a'+10 :
                         ch >= L'A' && ch <= L'F' ? ch-L'A'+10 : 16;
        if (digit >= base) break;
        if (value > (UINT_MAX-digit)/base) return {};
        value = value*base + digit;
        ++n;
    }
    if (!n || (decimal && n!=text.size())) return {};
    return value;
}

inline Guide Crash(unsigned code)
{
    const auto name = Name(code);
    const auto title = code ? std::format("BSOD 0X{:08X}",code) : std::string("BSOD / CODE UNAVAILABLE");
    const auto make = [&](const char* en, const wchar_t* ar) {
        return Guide{title, std::string(name), en, ar};
    };
    auto has = [&](std::string_view word){return name.find(word)!=name.npos;};
    if (code == 0x1CA)
        return make("System hung. Timer ticks stopped. If repeated, keep the dump and check driver changes.",
                    L"النظام تجمّد وتوقف عن معالجة نبضات التوقيت. لو اتكرر، احتفظ بملف العطل وراجع تغييرات التعريفات.");
    if (code == 0x124 || has("WHEA") || has("MACHINE_CHECK"))
        return make("Hardware error reported. Check WHEA events and run device diagnostics.",
                    L"ويندوز سجل خطأ عتاد. راجع أحداث الهاردوير وشغّل تشخيص الشركة المصنّعة قبل تغيير أي قطعة.");
    if (code == 0x9F)
        return make("A device stalled during a power change. Check sleep events and device drivers.",
                    L"جهاز تأخر أثناء تغيير وضع الطاقة. راجع أحداث السكون وتعريفات الأجهزة المتصلة.");
    if (code == 0x133)
        return make("Kernel work took too long. Review recent storage and device drivers and save the dump.",
                    L"تنفيذ مهمة في النواة استغرق وقتًا زائدًا. راجع تعريفات التخزين والأجهزة الأخيرة واحتفظ بملف العطل.");
    if (code == 0x101)
        return make("CPU clock response timed out. Check cooling and CPU settings if this repeats.",
                    L"تأخرت استجابة توقيت المعالج. لو اتكرر، راجع التبريد وإعدادات المعالج.");
    if (has("VIDEO") || has("GRAPHICS") || has("GPU") || has("DISPLAY") || has("DXG"))
        return make("Graphics path reported a fault. Review the display driver and GPU temperature.",
                    L"العطل مرتبط بعرض الرسوميات. راجع تعريف كارت الشاشة ودرجة حرارته.");
    if (has("BOOT_DEVICE") || has("STORAGE") || has("DISK") || has("FILE_SYSTEM") || has("INPAGE") || has("NTFS") || has("NVME"))
        return make("Storage or file access fault. Back up first. Check drive health and storage logs.",
                    L"في مشكلة وصول للملفات أو التخزين. انسخ بياناتك المهمة أولًا، وراجع صحة القرص وسجل التخزين.");
    if (has("MEMORY") || has("PFN_") || has("PAGE_FAULT") || has("POOL") || has("PTE") || code==0x50)
        return make("Memory access fault. Check drivers and run a RAM test. This alone cannot prove bad RAM.",
                    L"خطأ مرتبط بالذاكرة. راجع التعريفات واختبر الرام. الكود وحده ما يثبتش تلف الرام.");
    if (has("NETWORK") || has("NDIS") || has("WIFI"))
        return make("Network stack fault. Check the adapter driver and recent VPN changes.",
                    L"العطل مرتبط بمكونات الشبكة. راجع تعريف المحول وأي تغيير حديث في برامج الاتصال.");
    if (has("USB") || has("BLUETOOTH"))
        return make("Peripheral error. Check new devices, their cables and manufacturer drivers.",
                    L"عطل مرتبط بجهاز طرفي. راجع الأجهزة الجديدة والكابلات وتعريفات الشركة المصنّعة.");
    if (has("DRIVER") || has("IRQL") || has("VERIFIER") || has("PNP"))
        return make("Driver or kernel fault. Check recent device changes and the dump before updating.",
                    L"خطأ مرتبط بتعريف أو بنواة النظام. راجع آخر تغييرات الأجهزة وملف العطل قبل تحديث أي تعريف.");
    if (has("HYPERVISOR") || has("VIRT") || has("VMBUS"))
        return make("Virtualization fault. Review VM events and recent host updates.",
                    L"خطأ متعلق بالأنظمة الافتراضية. راجع سجلها وآخر تحديثات النظام المضيف.");
    if (has("ACPI") || has("BIOS") || has("FIRMWARE"))
        return make("Firmware interface error. Check the device support page and power logs.",
                    L"عطل متعلق ببرامج الجهاز الثابتة. راجع دعم الشركة وسجل الطاقة.");
    if (has("WATCHDOG") || has("TIMEOUT") || has("HANG"))
        return make("A response timed out. Check events near the crash and keep a dump if it repeats.",
                    L"انتهت مهلة الاستجابة. راجع الأحداث وقت التجمّد واحتفظ بملف العطل لو اتكرر.");
    if (has("CRITICAL_PROCESS") || has("WINLOGON") || has("REGISTRY") || has("CHECKSUM"))
        return make("Critical Windows component stopped or failed validation. Check DISM and SFC results.",
                    L"مكوّن أساسي في ويندوز توقف أو فشل التحقق منه. راجع نتائج فحص المكونات وملفات النظام.");
    if (has("MANUALLY_INITIATED"))
        return make("A manual crash or dump was requested. Check if a diagnostic tool was active.",
                    L"تم طلب إنشاء عطل أو تفريغ يدوي. راجع هل كانت أداة تشخيص شغالة وقتها.");
    if (has("EXCEPTION") || has("TRAP") || has("KMODE"))
        return make("Unhandled kernel exception. Check the dump for a module and review recent drivers.",
                    L"النواة واجهت استثناء غير معالج. راجع ملف العطل لمعرفة الوحدة المرتبطة وآخر التعريفات.");
    if (has("INITIALIZATION") || has("INIT_FAILURE") || has("BOOT"))
        return make("Startup or initialization failed. Review startup events and recent system changes.",
                    L"حصل فشل أثناء بدء أو تهيئة مكوّن. راجع سجل بدء التشغيل وآخر تغييرات النظام.");
    if (has("POWER") || has("SLEEP") || has("HIBER"))
        return make("Power state fault. Check sleep and resume events and relevant device drivers.",
                    L"في خلل متعلق بحالة الطاقة. راجع أحداث السكون والاستيقاظ والتعريفات المرتبطة.");
    if (has("SECURITY") || has("INTEGRITY") || has("GUARD"))
        return make("Windows reported an integrity fault. Check system files and recent system changes.",
                    L"ويندوز سجّل خللًا في سلامة النظام. افحص ملفات النظام وراجع التغييرات الأخيرة.");
    if (name.empty())
        return make("Stop code unavailable or unknown. Keep the dump and compare nearby system events.",
                    L"كود التوقف غير متوفر أو غير معروف. احتفظ بملف العطل وراجع أحداث النظام القريبة منه.");
    return make("Windows recorded a stop. Review the named code, dump and changes near the event.",
                L"ويندوز سجّل توقفًا. راجع اسم الكود وملف العطل والتغييرات وقتها. الكود وحده لا يحدد السبب الجذري.");
}

inline Guide Shutdown(unsigned count)
{
    return {"SHUTDOWN / EVENT 41", std::format("{} UNCLEAN REBOOTS / 30 DAYS", count),
            "Unclean shutdown. Check outage times. A UPS can help. If power was stable, check freezes.",
            L"إغلاق مفاجئ. قارن التوقيت بانقطاع الكهرباء وفكّر في مزود طاقة احتياطي. لو الكهرباء مستقرة راجع التجمّد."};
}

inline Guide Other(std::string_view label, const TaskOutcome& result)
{
    auto make=[&](const char* en,const wchar_t* ar) {return Guide{std::string(label), result.summary, en, ar};};
    if (result.summary=="NO RESTORE" || label=="RESTORE")
        return make("Restore point unavailable. Check System Protection before trying repairs again.",
                    L"تعذر تأكيد نقطة الاستعادة. راجع حماية النظام قبل إعادة محاولة الإصلاح.");
    if (result.summary=="REVIEW FIRST" || result.summary=="BACK UP FIRST")
        return make("Auto repair paused. Review disk and system checks and restart flags before retrying.",
                    L"الإصلاح التلقائي متوقف. راجع حالة القرص والنظام وطلبات إعادة التشغيل قبل المحاولة.");
    if (result.restartRequired)
        return make("Windows needs a restart. Save your work and restart on stable power. Scan again.",
                    L"مطلوب إعادة تشغيل. احفظ شغلك وأعد التشغيل مع استقرار الكهرباء ثم افحص تاني.");
    if (label=="SMART" || label=="DISK" || label=="EVENTS" || label=="VOLUMES")
        return make("Storage check needs review. Check the volume, free space and log. Back up before repair.",
                    L"فحص التخزين محتاج مراجعة. راجع القرص والمساحة والسجل. خذ نسخة احتياطية قبل الإصلاح.");
    if (label=="DRIVERS" || label=="USB TEST")
        return make("Device check needs review. See the log and Device Manager before changing drivers.",
                    L"راجع نتيجة فحص الأجهزة في السجل ومدير الأجهزة قبل تعديل التعريفات.");
    if (label.starts_with("DISM") || label.starts_with("SFC"))
        return make("Review the system file check and repair results. Rescan after servicing completes.",
                    L"راجع نتائج فحص وإصلاح ملفات النظام. أعد الفحص بعد اكتمال الصيانة.");
    if (label=="NET TEST" || label=="PING")
        return make("Network check incomplete. Check your adapter and router. Some routers block ping.",
                    L"تعذر تأكيد الاتصال. راجع محول الشبكة والراوتر. بعض الأجهزة تمنع الرد على الفحص.");
    if (label=="DEFENDER" || label=="DEF SCAN")
        return make("Review Windows Security for protection status, signatures and any alerts.",
                    L"راجع أمان ويندوز للتأكد من حالة الحماية وتحديثاتها وأي تنبيهات.");
    if (result.summary=="RAM PRESSURE")
        return make("High memory use. Review the top apps and close unused work after saving.",
                    L"استخدام الذاكرة مرتفع. راجع التطبيقات الأكثر استهلاكًا واحفظ شغلك قبل إغلاق غير الضروري.");
    return make("Review this result and its log entry. Confirm prerequisites before retrying.",
                L"راجع النتيجة وتفاصيل المهمة في السجل وتأكد من متطلباتها قبل المحاولة مرة أخرى.");
}
}
