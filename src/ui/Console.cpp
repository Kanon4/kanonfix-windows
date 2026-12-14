#include "ui/Console.h"

#include "core/TaskCatalog.h"
#include "ui/DeviceArt.h"
#include "ui/Layout.h"
#include "ui/PixelFont.h"
#include "ui/Sprites.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace kf::ui {

namespace {

constexpr double kPressSeconds = 0.12;
constexpr double kFlashSeconds = 1.4;
constexpr Rgba kListBackground = Hex(0x2f2f38);
constexpr Rgba kHeaderBackground = Hex(0x1d1d24);
constexpr Rgba kSelectedRow = Hex(0x5a5a6e);
constexpr Rgba kCheckboxFill = Hex(0x1d1d24);
constexpr Rgba kLabelLocked = Hex(0x7a7a88);

Rect RowRect(int index, bool compact)
{
    if (compact) return {layout::kList.x, 35 + 10 * index, layout::kList.width, 10};
    return {layout::kList.x, layout::kFirstRowTop + index * layout::kRowHeight, layout::kList.width, layout::kRowHeight};
}

Rect HelpRect(const Rect& row)
{
    return {row.x + layout::kRowHelp, row.y + 1, 9, 9};
}

bool Blinking(double now, double period = 0.5)
{
    return std::fmod(now, period) < period / 2;
}

}

Console::Console(std::span<const TaskDefinition> catalog, TaskRunner& runner, Connectivity& connectivity)
    : catalog_(catalog),
      runner_(runner),
      connectivity_(connectivity),
      pages_(kPageCount),
      checked_(catalog.size(), false),
      shell_(layout::kCanvasWidth, layout::kCanvasHeight)
{
    for (std::size_t index = 0; index < catalog_.size(); ++index) {
        const TaskInfo& info = catalog_[index].info;
        pages_[static_cast<std::size_t>(info.page)].push_back(index);
        checked_[index] = info.routine;
    }
    art::DrawShell(shell_);
    runner_.Refresh(snapshot_, revision_);
}

void Console::Update(double now)
{
    const double elapsed = lastUpdate_ > 0.0 ? std::max(0.0, now - lastUpdate_) : 0.0;
    lastUpdate_ = now;
    UpdateDrawer(now, elapsed);

    const bool finished = snapshot_.finished;
    runner_.Refresh(snapshot_, revision_);
    if (!finished && snapshot_.finished && !snapshot_.guides.empty()) ShowGuide();
    online_ = connectivity_.IsOnline();
    if (snapshot_.running || (!finished && snapshot_.finished)) {
        showResults_ = true;
    }
    lcd_.Advance(elapsed, snapshot_.running);
}

void Console::Render(Canvas& canvas, double now) const
{
    canvas.CopyFrom(shell_);
    const Control pressed = now < pressedUntil_ ? pressed_ : Control::None;
    art::DrawControls(canvas, pressed, online_);
    lcd_.Render(canvas, {layout::kLcd.x, layout::kLcd.y}, ScreenContent(), now);
    RenderList(canvas, now);
    RenderDrawer(canvas);
    popup_.Render(canvas, now, online_);
    tooltip_.Render(canvas, now);
}

Hit Console::HitTest(Point point) const
{
    if (popup_.IsOpen() && layout::kPopup.Contains(point)) {
        return {Control::Popup};
    }

    constexpr std::pair<Rect, Control> kButtons[] = {
        {layout::kPadUp, Control::Up},           {layout::kPadDown, Control::Down},
        {layout::kPadLeft, Control::Left},       {layout::kPadRight, Control::Right},
        {layout::kButtonA, Control::ButtonA},    {layout::kButtonB, Control::ButtonB},
        {layout::kStart, Control::Start},        {layout::kShoulderLeft, Control::ShoulderLeft},
        {layout::kShoulderRight, Control::ShoulderRight}, {layout::kPreviousPage, Control::PreviousPage},
        {layout::kNextPage, Control::NextPage},    {layout::kPower.Inflate(1), Control::Power},
    };
    for (const auto& [rect, control] : kButtons) {
        if (rect.Contains(point)) {
            return {control};
        }
    }

    const auto tasks = PageTasks();
    for (std::size_t row = 0; row < tasks.size(); ++row) {
        const Rect rect = RowRect(static_cast<int>(row), tasks.size() == 8);
        if (HelpRect(rect).Contains(point)) {
            return {Control::TaskHelp, tasks[row]};
        }
        if (rect.Contains(point)) {
            return {Control::TaskRow, tasks[row]};
        }
    }
    return {};
}

Control Console::Click(Point point, double now)
{
    const Hit hit = HitTest(point);
    if (hit.control != Control::None) {
        Activate(hit.control, hit.task, now);
    }
    return hit.control;
}

void Console::Press(Control control, double now)
{
    std::size_t task = 0;
    const auto tasks = PageTasks();
    if (cursor_ < tasks.size()) {
        task = tasks[cursor_];
    }
    Activate(control, task, now);
}

void Console::Escape() noexcept
{
    if (popup_.IsOpen()) popup_.Close();
    else expanded_ = false;
}

void Console::Activate(Control control, std::size_t task, double now)
{
    pressed_ = control;
    pressedUntil_ = now + kPressSeconds;
    tooltip_.Dismiss();

    if (popup_.IsOpen()) {
        if (control != Control::Up && control != Control::Down && control != Control::Left && control != Control::Right) {
            popup_.Close();
        }
        return;
    }

    switch (control) {
    case Control::Up:
        MoveCursor(-1);
        break;
    case Control::Down:
        MoveCursor(1);
        break;
    case Control::Left:
    case Control::ShoulderLeft:
    case Control::PreviousPage:
        ChangePage(-1);
        break;
    case Control::Right:
    case Control::ShoulderRight:
    case Control::NextPage:
        ChangePage(1);
        break;
    case Control::ButtonA:
        Toggle(task, now);
        break;
    case Control::ButtonB:
    case Control::TaskHelp:
        ShowHelp(task, now);
        break;
    case Control::TaskRow: {
        const auto tasks = PageTasks();
        cursor_ = static_cast<std::size_t>(std::ranges::find(tasks, task) - tasks.begin());
        Toggle(task, now);
        break;
    }
    case Control::Start:
        StartRun(now);
        break;
    case Control::Popup:
    case Control::Power:
    case Control::None:
        break;
    }
}

std::span<const std::size_t> Console::PageTasks() const noexcept
{
    return pages_[static_cast<std::size_t>(page_)];
}

bool Console::IsLocked(std::size_t task) const noexcept
{
    return catalog_[task].info.needsInternet && !online_;
}

bool Console::IsRoutineSelection() const noexcept
{
    for (std::size_t index = 0; index < catalog_.size(); ++index) {
        if (checked_[index] != catalog_[index].info.routine) {
            return false;
        }
    }
    return true;
}

void Console::SelectUpdateRepair()
{
    if (snapshot_.running) return;
    ClearSelection();
    page_ = static_cast<int>(TaskPage::Fix);
    const auto tasks = PageTasks();
    for (size_t row = 0; row < tasks.size(); ++row) {
        if (catalog_[tasks[row]].info.label == "WU FIX") {
            checked_[tasks[row]] = true;
            cursor_ = row;
            break;
        }
    }
    offset_ = 0;
    tab_ = 1;
    expanded_ = true;
}

void Console::SelectScan() noexcept
{
    if (snapshot_.running) return;
    for (std::size_t index = 0; index < catalog_.size(); ++index)
        checked_[index] = catalog_[index].info.page == TaskPage::Scan;
    showResults_ = false;
}

void Console::SelectRoutine() noexcept
{
    if (snapshot_.running) {
        return;
    }
    for (std::size_t index = 0; index < catalog_.size(); ++index) {
        checked_[index] = catalog_[index].info.routine;
    }
    showResults_ = false;
}

void Console::RecallChecks(double now)
{
    if (snapshot_.running) return;
    ULONGLONG mask{};
    DWORD bytes = sizeof(mask);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\KanonFix", L"ChecksV21", RRF_RT_REG_QWORD, nullptr, &mask, &bytes) != ERROR_SUCCESS) {
        Flash("NO HISTORY", now);
        return;
    }
    ClearSelection();
    runner_.SetAutoRepair(false);
    for (size_t i = 0; i < catalog_.size() && i < 64; ++i)
        checked_[i] = IsCheck(catalog_[i].info) && (mask & (1ULL << i)) != 0;
    tab_ = 1;
    offset_ = 0;
    expanded_ = true;
}

void Console::ClearSelection() noexcept
{
    if (snapshot_.running) {
        return;
    }
    std::fill(checked_.begin(), checked_.end(), false);
    showResults_ = false;
}

std::size_t Console::CheckedCount() const noexcept
{
    return static_cast<std::size_t>(std::count(checked_.begin(), checked_.end(), true));
}

void Console::ChangePage(int step) noexcept
{
    page_ = (page_ + step + kPageCount) % kPageCount;
    cursor_ = std::min(cursor_, PageTasks().empty() ? 0 : PageTasks().size() - 1);
}

void Console::MoveCursor(int step) noexcept
{
    const auto count = static_cast<int>(PageTasks().size());
    if (count > 0) {
        cursor_ = static_cast<std::size_t>((static_cast<int>(cursor_) + step + count) % count);
    }
}

void Console::Toggle(std::size_t task, double now)
{
    if (task >= catalog_.size()) {
        return;
    }
    if (snapshot_.running) {
        Flash("BUSY", now);
        return;
    }
    if (IsLocked(task)) {
        Flash("NEEDS NET", now);
        return;
    }
    offset_ = 0;
    checked_[task] = !checked_[task];
    showResults_ = false;
}

void Console::ShowHelp(std::size_t task, double now)
{
    if (task < catalog_.size()) {
        popup_.Open(catalog_[task].info, now);
    }
}

void Console::StartRun(double now)
{
    if (snapshot_.running) {
        Flash("RUNNING", now);
        return;
    }
    std::vector<std::size_t> selection;
    for (std::size_t index = 0; index < checked_.size(); ++index) {
        if (checked_[index] && !IsLocked(index)) {
            selection.push_back(index);
        }
    }
    if (selection.empty()) {
        Flash("PICK A TASK", now);
        return;
    }
    std::wstring plan;
    bool changes = false, autoPlan = false;
    for (const auto index : selection) {
        const auto& info = catalog_[index].info;
        if (runner_.AutoRepair() && !info.repairs.front().empty()) autoPlan = true;
        if (IsCheck(info)) continue;
        changes = true;
        plan += std::wstring(info.label.begin(), info.label.end()) + L"  ";
        plan += std::wstring(info.helpEnglish.begin(), info.helpEnglish.end()) + L"\n";
    }
    if (IsRoutineSelection()) {
        plan = L"Routine repair / إصلاح روتيني\n";
        for (auto i : selection) {
            const auto label = catalog_[i].info.label;
            plan += std::wstring(label.begin(), label.end()) + L"  ";
        }
        plan += L"\n\nChecks Windows, disks, devices, crashes and updates. Cleans temp files over 24 hours old "
                L"and crash data including MEMORY.DMP over 30 days old. Flushes DNS, syncs time and updates and scans "
                L"with Defender. Online tasks require a connection.\n"
                L"فحص النظام والأقراص والأجهزة والأعطال والتحديثات. حذف المؤقت الأقدم من يوم وملفات الأعطال "
                L"الأقدم من 30 يومًا. مسح ذاكرة أسماء المواقع وضبط الوقت وتحديث الحماية وفحص الجهاز.\n";
    }
    if (autoPlan) {
        changes = true;
        plan += L"\nAuto-repair may run DISM and SFC, schedule checks of affected volumes on restart or offer drivers "
                L"for approval. Repairs continue if restore point creation fails. Back up first and use stable power.\n"
                L"الإصلاح التلقائي قد يصلح ملفات النظام ويجدول فحص الأقسام المتأثرة عند إعادة التشغيل ويعرض التعريفات للموافقة. "
                L"الإصلاح يستمر حتى لو فشل إنشاء نقطة استعادة. احفظ نسخة احتياطية وتأكد من استقرار الكهرباء.\n";
    }
    if (changes && MessageBoxW(GetActiveWindow(), (plan + L"\nChanges may be permanent. Continue?").c_str(),
                               L"KanonFix - Review changes", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    ULONGLONG checks = 0;
    for (auto i : selection) if (i < 64 && IsCheck(catalog_[i].info)) checks |= 1ULL << i;
    if (runner_.Start(std::move(selection))) {
        // Persist selection only. Loading is an explicit user action, never a startup command.
        if (checks) RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\KanonFix", L"ChecksV21", REG_QWORD, &checks, sizeof(checks));
        offset_ = 0;
        runner_.Refresh(snapshot_, revision_);
        showResults_ = true;
        flashUntil_ = 0.0;
    }
}

void Console::Flash(std::string message, double now)
{
    flash_ = std::move(message);
    flashUntil_ = now + kFlashSeconds;
}

std::string Console::Verdict() const
{
    const auto cancelled = std::ranges::count(snapshot_.statuses, TaskStatus::Cancelled);
    if (cancelled > 0) {
        return "STOPPED";
    }
    if (snapshot_.failures > 0) {
        return std::format("{} FAILED", snapshot_.failures);
    }
    if (snapshot_.warnings > 0) {
        return snapshot_.warnings == 1 ? "1 WARNING" : std::format("{} WARNINGS", snapshot_.warnings);
    }
    if (snapshot_.skipped > 0) {
        return std::format("{} SKIPPED", snapshot_.skipped);
    }
    return "ALL OK";
}

LcdContent Console::ScreenContent() const
{
    LcdContent content;
    content.online = online_;
    content.corner = std::string(PageName(static_cast<TaskPage>(page_)));

    if (lastUpdate_ < flashUntil_) {
        content.message = flash_;
        return content;
    }

    if (snapshot_.running && snapshot_.current) {
        const TaskInfo& info = catalog_[*snapshot_.current].info;
        content.corner = std::format("{}/{}", snapshot_.position, snapshot_.total);
        content.title = std::string(info.label);
        content.value = std::format("{}%", snapshot_.percent);
        content.detail = snapshot_.detail;
        content.progress = snapshot_.percent;
        if (snapshot_.mediaRepair && snapshot_.stopping) content.detail = "STOP REQUESTED";
        if (snapshot_.cleanup) {
            const auto now = GetTickCount64();
            const auto seconds = (now - snapshot_.taskAt) / 1000;
            if (!snapshot_.percent) {
                content.value = std::format("{:02}:{:02}", seconds / 60, seconds % 60);
                content.progress = -1;
            } else content.detail = "DISM CLEANUP";
            if (snapshot_.Quiet(now)) content.detail = "NO CHANGE 5+ MIN";
            if (snapshot_.stopping) content.detail = "STOP AFTER DISM";
        }
        return content;
    }

    if (showResults_ && snapshot_.finished) {
        content.message = Verdict();
        if (snapshot_.restartRequired) {
            content.subMessage = "RESTART PC";
        } else if (!snapshot_.guides.empty()) {
            content.subMessage = "GUIDE - F2";
        } else if (snapshot_.repairsAdded > 0) {
            content.subMessage = "CHECK RESULT";
        }
        content.blink = snapshot_.restartRequired;
        return content;
    }

    const std::size_t checked = CheckedCount();
    content.message = "PRESS START";
    if (checked == 1 && std::ranges::any_of(PageTasks(), [this](size_t i) {
        return checked_[i] && catalog_[i].info.label == "WU FIX";
    })) {
        content.subMessage = "WU REPAIR";
    } else if (IsRoutineSelection()) {
        content.subMessage = "ROUTINE REPAIR";
    } else {
        content.subMessage = checked > 0 ? std::format("{} TASKS SET", checked) : "A: SELECT";
    }
    content.blink = true;
    return content;
}

void Console::RenderList(Canvas& canvas, double now) const
{
    const Rect list = layout::kList;
    canvas.FillRect(list, palette::kOutline);
    canvas.FillRect(list.Inflate(-1), kListBackground);

    const Rect header{list.x + 1, list.y + 1, list.width - 2, layout::kFirstRowTop - list.y - 2};
    canvas.FillRect(header, kHeaderBackground);
    const std::string_view name = PageName(static_cast<TaskPage>(page_));
    font::Print(canvas, name, list.x + (list.width - font::TextWidth(name)) / 2, layout::kHeaderTop + 1, palette::kPaper);
    font::Print(canvas, "<", layout::kPreviousPage.x + 4, layout::kHeaderTop + 1, palette::kButton);
    font::Print(canvas, ">", layout::kNextPage.x + 3, layout::kHeaderTop + 1, palette::kButton);

    const auto tasks = PageTasks();
    for (std::size_t row = 0; row < tasks.size(); ++row) {
        RenderRow(canvas, tasks[row], RowRect(static_cast<int>(row), tasks.size() == 8).y, row == cursor_ && !popup_.IsOpen(), now);
    }
}

void Console::RenderRow(Canvas& canvas, std::size_t task, int top, bool selected, double now) const
{
    const TaskInfo& info = catalog_[task].info;
    const int left = layout::kList.x;
    if (selected) {
        canvas.FillRect({left + 1, top, layout::kList.width - 2, PageTasks().size()==8 ? 10 : layout::kRowHeight}, kSelectedRow);
    }

    RenderMarker(canvas, task, {left + layout::kRowCheckbox, top + 2}, now);
    sprites::Draw(canvas, sprites::Icon(info.icon), sprites::IconTint(info.tint), {left + layout::kRowIcon, top + 1});
    font::Print(canvas, info.label.substr(0, 8), left + layout::kRowLabel, top + 2,
                IsLocked(task) ? kLabelLocked : palette::kPaper);

    int badge = left + layout::kRowBadges;
    if (info.needsInternet) {
        sprites::Draw(canvas, sprites::kNetwork, online_ ? palette::kNetworkBadge : palette::kLocked, {badge, top + 3});
        badge += 7;
    }
    if (info.needsRestart) {
        sprites::Draw(canvas, sprites::kRestart, palette::kRestartBadge, {badge, top + 3});
    }

    const Rect help = HelpRect({left, top, layout::kList.width, layout::kRowHeight});
    canvas.FillEllipse(help, palette::kButton);
    font::Print(canvas, "?", help.x + 2, help.y + 1, palette::kWhite);
}

void Console::RenderMarker(Canvas& canvas, std::size_t task, Point origin, double now) const
{
    const Rect box{origin.x, origin.y, 7, 7};
    const Point inner{origin.x + 1, origin.y + 1};
    canvas.FillRect(box, palette::kPaper);
    canvas.FillRect(box.Inflate(-1), kCheckboxFill);

    const TaskStatus status = showResults_ && task < snapshot_.statuses.size() ? snapshot_.statuses[task] : TaskStatus::Idle;
    switch (status) {
    case TaskStatus::Running:
        if (Blinking(now)) {
            canvas.FillRect(box.Inflate(-2), palette::kStatusWarning);
        }
        return;
    case TaskStatus::Pending:
        canvas.FillRect({origin.x + 3, origin.y + 3, 1, 1}, palette::kPaper);
        return;
    case TaskStatus::Ok:
        sprites::Draw(canvas, sprites::kCheck, palette::kStatusOk, inner);
        return;
    case TaskStatus::Warning:
        sprites::Draw(canvas, sprites::kCheck, palette::kStatusWarning, inner);
        return;
    case TaskStatus::Failed:
        sprites::Draw(canvas, sprites::kCross, palette::kStatusFailed, inner);
        return;
    case TaskStatus::Skipped:
    case TaskStatus::Cancelled:
        sprites::Draw(canvas, sprites::kCross, palette::kStatusSkipped, inner);
        return;
    case TaskStatus::Idle:
        break;
    }

    if (IsLocked(task)) {
        sprites::Draw(canvas, sprites::kCross, palette::kLocked, inner);
    } else if (checked_[task]) {
        sprites::Draw(canvas, sprites::kCheck, palette::kStatusOk, inner);
    }
}

std::optional<Rect> Console::TooltipBounds(double now) const
{
    return tooltip_.Bounds(layout::kCanvasWidth, layout::kCanvasHeight, now);
}

void Console::Hover(Point point, double now)
{
    tooltip_.Track(TooltipAt(point), point, now);
}

TooltipTarget Console::TooltipAt(Point point) const
{
    const Hit hit = HitTest(point);
    if (popup_.IsOpen()) {
        return hit.control == Control::Popup ? TooltipTarget{"CLICK OR PRESS B TO CLOSE"} : TooltipTarget{};
    }

    switch (hit.control) {
    case Control::Up:
        return {"MOVE UP THE LIST"};
    case Control::Down:
        return {"MOVE DOWN THE LIST"};
    case Control::Left:
    case Control::PreviousPage:
        return {"PREVIOUS PAGE"};
    case Control::Right:
    case Control::NextPage:
        return {"NEXT PAGE"};
    case Control::ButtonA:
        return {"A: TICK OR UNTICK THE TASK\nKEY: Z OR SPACE"};
    case Control::ButtonB:
        return {"B: EXPLAIN THE TASK\nKEY: X OR F1"};
    case Control::Start:
        return snapshot_.running ? TooltipTarget{"RUNNING\nRIGHT-CLICK > STOP TASKS"}
                                 : TooltipTarget{"START: RUN THE TICKED TASKS\nKEY: ENTER"};
    case Control::ShoulderLeft:
        return {"L: PREVIOUS PAGE\nKEY: Q"};
    case Control::ShoulderRight:
        return {"R: NEXT PAGE\nKEY: E"};
    case Control::TaskRow:
        return TaskTooltip(hit.task);
    case Control::TaskHelp:
        return {"WHAT DOES THIS TASK DO?"};
    case Control::Power:
        return {"EXIT KANONFIX\nKEY: ALT+F4"};
    case Control::Popup:
    case Control::None:
        break;
    }

    if (layout::kLed.Inflate(2).Contains(point)) {
        return {online_ ? "NET LIGHT: ONLINE" : "NET LIGHT: NO INTERNET"};
    }
    if (layout::kLcd.Contains(point)) {
        return {"SCREEN: SHOWS WHAT IS RUNNING"};
    }
    if (InsideRoundRect(layout::kBody, layout::kBodyRadius, point.x + 0.5, point.y + 0.5)) {
        return {"DRAG TO MOVE\nRIGHT-CLICK FOR MENU", 1.5};
    }
    return {};
}

TooltipTarget Console::TaskTooltip(std::size_t task) const
{
    const TaskInfo& info = catalog_[task].info;
    std::string text;
    if (IsLocked(task)) {
        text = "NEEDS INTERNET\nYOU ARE OFFLINE";
    } else if (snapshot_.running) {
        text = "WAIT FOR THE RUN TO FINISH";
        if (task < snapshot_.addedByRepair.size() && snapshot_.addedByRepair[task]) {
            text += "\nADDED BY AUTO-REPAIR";
        }
    } else {
        text = checked_[task] ? "CLICK TO UNTICK" : "CLICK TO TICK";
        if (info.needsInternet) {
            text += "\nUSES THE INTERNET";
        }
    }
    if (info.needsRestart) {
        text += "\nFINISHES AFTER A RESTART";
    }
    if (info.routine) {
        text += "\nROUTINE REPAIR";
    }
    return {text};
}

}
