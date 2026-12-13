#include "core/TaskCatalog.h"

#include "tasks/Tasks.h"

namespace kf {

namespace {

constexpr TaskDefinition kTasks[] = {
    {.info = {.label = "DISM CHK", .page = TaskPage::Scan, .icon = TaskIcon::Shield, .tint = TaskTint::Blue,
              .routine = true, .repairs = {"DISM FIX"},
              .helpEnglish = "Verifies Windows components. Auto-repair is optional.",
              .helpArabic = L"بيفحص مكونات ويندوز. الإصلاح التلقائي اختياري."},
     .run = tasks::ScanComponentStore},
    {.info = {.label = "SFC CHK", .page = TaskPage::Scan, .icon = TaskIcon::File, .tint = TaskTint::Paper,
              .routine = true, .repairs = {"DISM FIX", "SFC FIX"},
              .helpEnglish = "Verifies protected files. Auto-repair is optional.",
              .helpArabic = L"بيفحص ملفات النظام. الإصلاح التلقائي اختياري."},
     .run = tasks::VerifySystemFiles},
    {.info = {.label = "DISK", .page = TaskPage::Scan, .icon = TaskIcon::Grass, .tint = TaskTint::Grass,
              .routine = true,
              .helpEnglish = "Scans the Windows volume. Disk repair is manual only.",
              .helpArabic = L"بيفحص قسم ويندوز. الإصلاح يدوي فقط."},
     .run = tasks::ScanSystemDrive},
    {.info = {.label = "SMART", .page = TaskPage::Scan, .icon = TaskIcon::Heart, .tint = TaskTint::Red,
              .routine = true,
              .helpEnglish = "Reads drive health: wear, read and write errors, temperature.",
              .helpArabic = L"بيقرا صحة الهاردات: الاستهلاك وأخطاء القراءة والكتابة والحرارة."},
     .run = tasks::ReadDriveHealth},
    {.info = {.label = "EVENTS", .page = TaskPage::Scan, .icon = TaskIcon::Scroll, .tint = TaskTint::Paper,
              .routine = true,
              .helpEnglish = "Disk events in 30 days. Check the affected drive before repair.",
              .helpArabic = L"سجل أخطاء الأقراص خلال 30 يوم. راجع القرص المتأثر قبل الإصلاح."},
     .run = tasks::ReviewDiskEvents},
    {.info = {.label = "DRIVERS", .page = TaskPage::Scan, .icon = TaskIcon::Chip, .tint = TaskTint::Chip,
              .routine = true,
              .helpEnglish = "Checks devices. No automatic driver installation.",
              .helpArabic = L"بيفحص الأجهزة من غير تثبيت تلقائي للتعريفات."},
     .run = tasks::ReviewDrivers},
    {.info = {.label = "BSOD", .page = TaskPage::Scan, .icon = TaskIcon::Skull, .tint = TaskTint::Bone,
              .routine = true,
              .helpEnglish = "Reads blue screen records from the last 90 days and names the cause.",
              .helpArabic = L"بيقرا سجلات الشاشات الزرقا في آخر 90 يوم ويقول سببها."},
     .run = tasks::ReviewCrashes},


    {.info = {.label = "PERF", .page = TaskPage::Diagnose, .icon = TaskIcon::Chip, .tint = TaskTint::Chip,
              .helpEnglish = "Top CPU, RAM and I/O users. Open the drawer for details.",
              .helpArabic = L"أكتر البرامج استخداما للمعالج والذاكرة والقراءة والكتابة."},
     .run = tasks::Performance},
    {.info = {.label = "STARTUP", .page = TaskPage::Diagnose, .icon = TaskIcon::Scroll, .tint = TaskTint::Paper,
              .helpEnglish = "Lists startup items. Boot details in log if available.",
              .helpArabic = L"برامج بدء التشغيل وبيانات الإقلاع لو متاحة."},
     .run = tasks::Startup},
    {.info = {.label = "VOLUMES", .page = TaskPage::Diagnose, .icon = TaskIcon::Grass, .tint = TaskTint::Grass,
              .helpEnglish = "Free space and TRIM for each fixed volume.",
              .helpArabic = L"المساحة الفاضية ودعم تريم لكل قسم."},
     .run = tasks::Volumes},
    {.info = {.label = "TMP SIZE", .page = TaskPage::Diagnose, .icon = TaskIcon::Trash, .tint = TaskTint::Gray,
              .helpEnglish = "Measures temp folders including locked and new files.",
              .helpArabic = L"بيحسب حجم الملفات المؤقتة بما فيها المقفولة والحديثة."},
     .run = tasks::SpacePreview},
    {.info = {.label = "NET TEST", .page = TaskPage::Diagnose, .icon = TaskIcon::Globe, .tint = TaskTint::Sky,
              .helpEnglish = "Checks adapters, DNS settings, proxy, Wi-Fi and connectivity.",
              .helpArabic = L"بيفحص إعدادات الشبكة والإشارة والاتصال."},
     .run = tasks::LinkCheck},
    {.info = {.label = "PING", .page = TaskPage::Diagnose, .icon = TaskIcon::Globe, .tint = TaskTint::Blue,
              .helpEnglish = "Six IPv4 gateway pings. A router may block echo requests.",
              .helpArabic = L"بيقيس الاستجابة للراوتر. بعض الأجهزة بتمنع الرد."},
     .run = tasks::Gateway},
    {.info = {.label = "WU CHECK", .page = TaskPage::Diagnose, .icon = TaskIcon::Shield, .tint = TaskTint::Blue,
              .helpEnglish = "Finds Windows Update failures in the past 30 days.",
              .helpArabic = L"أخطاء تحديثات ويندوز خلال آخر شهر."},
     .run = tasks::UpdatesCheck},
    {.info = {.label = "RESTORE", .page = TaskPage::Fix, .icon = TaskIcon::Chest, .tint = TaskTint::Wood,
              .helpEnglish = "Creates a restore point before any repair. Needs System Protection on the Windows drive.",
              .helpArabic = L"بيعمل نقطة استعادة قبل أي إصلاح. محتاج System Protection يكون شغال على درايف الويندوز."},
     .run = tasks::CreateRestorePoint},
    {.info = {.label = "DISM FIX", .page = TaskPage::Fix, .icon = TaskIcon::Shield, .tint = TaskTint::Blue,
              .needsInternet = true,
              .helpEnglish = "Repairs the component store from Windows Update. Falls back to a mounted Windows ISO.",
              .helpArabic = L"بيصلح مخزن المكونات من Windows Update، ولو فشل بيدور على ISO ويندوز متركب."},
     .run = tasks::RepairComponentStore},
    {.info = {.label = "SFC FIX", .page = TaskPage::Fix, .icon = TaskIcon::File, .tint = TaskTint::Paper,
              .helpEnglish = "Replaces corrupted system files. Always runs after DISM.",
              .helpArabic = L"بيبدل ملفات النظام التالفة. دايمًا بيشتغل بعد DISM."},
     .run = tasks::RepairSystemFiles},
    {.info = {.label = "DISK FIX", .page = TaskPage::Fix, .icon = TaskIcon::Grass, .tint = TaskTint::Grass,
              .needsRestart = true,
              .helpEnglish = "Repairs the file system and bad sectors on the next restart. Can take hours on a hard disk.",
              .helpArabic = L"بيصلح نظام الملفات والقطاعات التالفة مع الـ Restart الجاي، وممكن ياخد ساعات على الهارد العادي."},
     .run = tasks::ScheduleDiskRepair},
    {.info = {.label = "WU RESET", .page = TaskPage::Fix, .icon = TaskIcon::Gear, .tint = TaskTint::Gray,
              .helpEnglish = "Resets Windows Update services and caches when updates keep failing.",
              .helpArabic = L"بيعمل Reset لخدمات وكاش Windows Update لما التحديثات تفضل تفشل."},
     .run = tasks::ResetWindowsUpdate},
    {.info = {.label = "ICONS", .page = TaskPage::Fix, .icon = TaskIcon::File, .tint = TaskTint::Gold,
              .helpEnglish = "Rebuilds the icon and thumbnail caches and restarts Explorer.",
              .helpArabic = L"بيعيد بناء كاش الأيقونات والصور المصغرة ويعيد تشغيل Explorer."},
     .run = tasks::RebuildIconCache},
    {.info = {.label = "RAM TEST", .page = TaskPage::Fix, .icon = TaskIcon::Chip, .tint = TaskTint::Chip,
              .needsRestart = true,
              .helpEnglish = "Schedules the Windows memory test on the next restart.",
              .helpArabic = L"بيجدول اختبار الرامات مع الـ Restart الجاي."},
     .run = tasks::ScheduleMemoryTest},

    {.info = {.label = "TEMP", .page = TaskPage::Clean, .icon = TaskIcon::Trash, .tint = TaskTint::Gray,

              .helpEnglish = "Deletes your temp files older than one day and reports the space freed.",
              .helpArabic = L"بيمسح ملفاتك المؤقتة اللي عدى عليها يوم، وبيقولك وفّر قد إيه."},
     .run = tasks::CleanUserTemp},
    {.info = {.label = "WIN TEMP", .page = TaskPage::Clean, .icon = TaskIcon::Trash, .tint = TaskTint::Paper,

              .helpEnglish = "Deletes system temp files older than one day.",
              .helpArabic = L"بيمسح ملفات النظام المؤقتة اللي عدى عليها يوم."},
     .run = tasks::CleanWindowsTemp},
    {.info = {.label = "WU CACHE", .page = TaskPage::Clean, .icon = TaskIcon::Trash, .tint = TaskTint::Blue,
              .helpEnglish = "Clears downloaded Windows Update files.",
              .helpArabic = L"بيمسح ملفات التحديثات اللي اتنزلت."},
     .run = tasks::CleanUpdateCache},
    {.info = {.label = "WINSXS", .page = TaskPage::Clean, .icon = TaskIcon::Gear, .tint = TaskTint::Gold,
              .helpEnglish = "Removes old component versions with DISM cleanup.",
              .helpArabic = L"بيشيل النسخ القديمة من المكونات اللي اتبدلت."},
     .run = tasks::CleanComponentStore},
    {.info = {.label = "RECYCLE", .page = TaskPage::Clean, .icon = TaskIcon::Trash, .tint = TaskTint::Grass,
              .helpEnglish = "Empties the recycle bin on all drives.",
              .helpArabic = L"بيفضي سلة المحذوفات من كل الدرايفات."},
     .run = tasks::EmptyRecycleBin},
    {.info = {.label = "CRASHES", .page = TaskPage::Clean, .icon = TaskIcon::Skull, .tint = TaskTint::Bone,

              .helpEnglish = "Removes reports and small dumps older than 30 days. Keeps MEMORY.DMP.",
              .helpArabic = L"بيحذف تقارير وملفات أعطال أقدم من 30 يوم ويحتفظ بملف تفريغ الذاكرة الرئيسي."},
     .run = tasks::CleanCrashReports},
    {.info = {.label = "DO CACHE", .page = TaskPage::Clean, .icon = TaskIcon::Globe, .tint = TaskTint::Gray,
              .helpEnglish = "Clears the Delivery Optimization cache.",
              .helpArabic = L"بيمسح كاش Delivery Optimization."},
     .run = tasks::CleanDeliveryOptimization},

    {.info = {.label = "NET RST", .page = TaskPage::Network, .icon = TaskIcon::Globe, .tint = TaskTint::Sky,
              .needsRestart = true,
              .helpEnglish = "Resets Winsock and TCP/IP. Fixes most connection problems.",
              .helpArabic = L"بيعمل Reset لـ Winsock وTCP/IP. بيحل أغلب مشاكل الاتصال."},
     .run = tasks::ResetNetworkStack},
    {.info = {.label = "DNS", .page = TaskPage::Network, .icon = TaskIcon::Globe, .tint = TaskTint::Blue,

              .helpEnglish = "Flushes the DNS cache.",
              .helpArabic = L"بيمسح كاش الـ DNS."},
     .run = tasks::FlushDns},
    {.info = {.label = "TIME", .page = TaskPage::Network, .icon = TaskIcon::Clock, .tint = TaskTint::Gold,
              .needsInternet = true,

              .helpEnglish = "Syncs the system clock with the time server.",
              .helpArabic = L"بيظبط ساعة الجهاز من سيرفر الوقت."},
     .run = tasks::SyncClock},
    {.info = {.label = "DEF UPD", .page = TaskPage::Network, .icon = TaskIcon::Shield, .tint = TaskTint::Red,
              .needsInternet = true,

              .helpEnglish = "Updates Microsoft Defender signatures.",
              .helpArabic = L"بيحدّث تعريفات Microsoft Defender."},
     .run = tasks::UpdateDefender},
    {.info = {.label = "DEF SCAN", .page = TaskPage::Network, .icon = TaskIcon::Shield, .tint = TaskTint::Grass,

              .helpEnglish = "Runs a Microsoft Defender quick scan.",
              .helpArabic = L"بيعمل فحص سريع بـ Microsoft Defender."},
     .run = tasks::RunDefenderScan},
    {.info = {.label = "DRV UPD", .page = TaskPage::Network, .icon = TaskIcon::Chip, .tint = TaskTint::Chip,
              .needsInternet = true,
              .helpEnglish = "Downloads and installs driver updates from Windows Update.",
              .helpArabic = L"بينزّل ويثبّت تحديثات التعريفات من Windows Update."},
     .run = tasks::UpdateDrivers},
    {.info = {.label = "APP UPD", .page = TaskPage::Network, .icon = TaskIcon::Gear, .tint = TaskTint::Sky,
              .needsInternet = true,
              .helpEnglish = "Updates installed apps with winget and accepts their licenses.",
              .helpArabic = L"بيحدّث البرامج المتثبتة عن طريق winget وبيوافق على تراخيصها."},
     .run = tasks::UpdateApps},

    {.info = {.label = "AUDIO", .page = TaskPage::Tools, .icon = TaskIcon::Gear, .tint = TaskTint::Blue,
              .helpEnglish = "Restarts Windows Audio. Interrupts playback.",
              .helpArabic = L"بيعيد تشغيل خدمة الصوت وبيوقف التشغيل الحالي."},
     .run = tasks::AudioFix},
    {.info = {.label = "PRINT", .page = TaskPage::Tools, .icon = TaskIcon::Gear, .tint = TaskTint::Blue,
              .helpEnglish = "Restarts the print spooler. Active jobs may pause.",
              .helpArabic = L"بيعيد تشغيل خدمة الطباعة. المهام الحالية ممكن تتوقف."},
     .run = tasks::PrintFix},
    {.info = {.label = "SEARCH", .page = TaskPage::Tools, .icon = TaskIcon::Gear, .tint = TaskTint::Blue,
              .helpEnglish = "Restarts the Windows Search service.",
              .helpArabic = L"بيعيد تشغيل خدمة البحث."},
     .run = tasks::SearchFix},
    {.info = {.label = "BT FIX", .page = TaskPage::Tools, .icon = TaskIcon::Gear, .tint = TaskTint::Blue,
              .helpEnglish = "Restarts Bluetooth support. Devices may disconnect.",
              .helpArabic = L"بيعيد تشغيل خدمة البلوتوث. الأجهزة ممكن تفصل."},
     .run = tasks::BluetoothFix},
    {.info = {.label = "FONT FIX", .page = TaskPage::Tools, .icon = TaskIcon::Gear, .tint = TaskTint::Blue,
              .helpEnglish = "Restarts the Windows Font Cache service.",
              .helpArabic = L"بيعيد تشغيل خدمة الخطوط."},
     .run = tasks::FontFix},
    {.info = {.label = "STORE", .page = TaskPage::Tools, .icon = TaskIcon::Gear, .tint = TaskTint::Blue,
              .helpEnglish = "Runs Microsoft Store cache reset as the signed-in user.",
              .helpArabic = L"بيعيد ضبط كاش المتجر بصلاحيات المستخدم."},
     .run = tasks::StoreFix},
    {.info = {.label = "USB TEST", .page = TaskPage::Tools, .icon = TaskIcon::Gear, .tint = TaskTint::Blue,
              .helpEnglish = "Checks USB device status without changing drivers.",
              .helpArabic = L"بيفحص حالة أجهزة يو إس بي بدون تعديل التعريفات."},
     .run = tasks::UsbCheck},
};

}

std::span<const TaskDefinition> TaskCatalog() noexcept
{
    return kTasks;
}

std::string_view PageName(TaskPage page) noexcept
{
    switch (page) {
    case TaskPage::Scan:
        return "SCAN";
    case TaskPage::Fix:
        return "FIX";
    case TaskPage::Clean:
        return "CLEAN";
    case TaskPage::Diagnose:
        return "CHECK";
    case TaskPage::Tools:
        return "TOOLS";
    case TaskPage::Network:
        return "NET+";
    }
    return "";
}

}
