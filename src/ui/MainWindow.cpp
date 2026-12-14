#include "ui/MainWindow.h"

#include "app/Version.h"
#include "platform/Handle.h"
#include "platform/Paths.h"
#include "platform/UserSession.h"
#include "ui/Layout.h"
#include "ui/Sprites.h"

#include <windowsx.h>
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")

#include <algorithm>
#include <filesystem>

namespace kf::ui {

namespace {

constexpr UINT_PTR kFrameTimer = 1;
constexpr UINT kFrameMilliseconds = 16;
constexpr double kLcdGridShade = 0.92;
constexpr int kIconSize = 32;
constexpr wchar_t kTitle[] = L"KanonFix";

enum MenuCommand : UINT { kOpenLog = 1, kReports, kRecovery, kRecall, kRoutine, kUpdateRepair, kScanOnly, kDeepScan, kClearTicks, kAutoRepair, kAlwaysOnTop, kMinimize, kStop, kExit };

std::uint32_t Premultiplied(Rgba color, double shade = 1.0)
{
    const double alpha = color.a / 255.0;
    const auto channel = [&](std::uint8_t value) { return static_cast<std::uint32_t>(ToChannel(value * alpha * shade)); };
    return (static_cast<std::uint32_t>(color.a) << 24) | (channel(color.r) << 16) | (channel(color.g) << 8) | channel(color.b);
}

HBITMAP CreateCanvasBitmap(int width, int height, std::uint32_t** bits)
{
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    *bits = static_cast<std::uint32_t*>(pixels);
    return bitmap;
}

int ScaleForDpi(UINT dpi)
{
    return std::max(2, static_cast<int>(2 * dpi / USER_DEFAULT_SCREEN_DPI));
}

}

MainWindow::MainWindow(HINSTANCE instance, Console& console, TaskRunner& runner)
    : instance_(instance), console_(console), runner_(runner), art_(layout::kCanvasWidth, layout::kCanvasHeight),
      previous_(art_.Width(), art_.Height())
{
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance_;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kClassName;
    RegisterClassExW(&windowClass);

    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW, kClassName, kTitle, WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, 0, 0, 0,
                              0, nullptr, nullptr, instance_, this);
    if (!window_) {
        return;
    }

    memoryDc_ = CreateCompatibleDC(nullptr);
    ApplyScale(GetDpiForWindow(window_));

    POINT cursor{};
    GetCursorPos(&cursor);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const RECT& work = monitor.rcWork;
    const int width = art_.Width() * scale_;
    const int height = 156 * scale_;
    SetWindowPos(window_, nullptr, work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2,
                 width, height, SWP_NOZORDER | SWP_NOACTIVATE);

    SetPixelIcon();
    Frame();
    ShowWindow(window_, SW_SHOW);

}

MainWindow::~MainWindow()
{
    if (window_) {
        DestroyWindow(window_);
    }
    if (memoryDc_) {
        SelectObject(memoryDc_, previousBitmap_);
        DeleteDC(memoryDc_);
    }
    DeleteObject(bitmap_);
    DeleteObject(arabicFont_);
    DestroyIcon(icon_);
}

int MainWindow::Run()
{
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}

LRESULT CALLBACK MainWindow::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<MainWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY && self) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        self->window_ = nullptr;
        self = nullptr;
    }
    return self ? self->Handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT MainWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_TIMER:
        if (wParam == kFrameTimer) {
            Frame();
        }
        return 0;
    case WM_NCHITTEST:
        return HitTest(lParam);
    case WM_MOUSEWHEEL:
        if (console_.Expanded()) console_.ScrollDrawer(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1);
        return 0;
    case WM_LBUTTONDOWN:
        if (const auto point = ToArt({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}); console_.DrawerHit(point)) {
            console_.DrawerClick(point);
            Frame();
            return 0;
        }
        if (console_.Click(ToArt({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}), Now()) == Control::Power) {
            PostMessageW(window_, WM_CLOSE, 0, 0);
        }
        return 0;
    case WM_NCLBUTTONDBLCLK:
        return 0;
    case WM_KEYDOWN:
        OnKey(wParam);
        return 0;
    case WM_CONTEXTMENU: {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (lParam == -1) {
            RECT bounds{};
            GetWindowRect(window_, &bounds);
            point = {(bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2};
        }
        ShowMenu(point);
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_MAXIMIZE) {
            return 0;
        }
        break;
    case WM_DPICHANGED: {
        ApplyScale(HIWORD(wParam));
        const auto* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(window_, nullptr, suggested->left, suggested->top, art_.Width() * scale_, art_.Height() * scale_,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        Frame();
        return 0;
    }
    case WM_CLOSE:
        if (ConfirmClose()) {
            DestroyWindow(window_);
        }
        return 0;
    case WM_DESTROY:
        KillTimer(window_, kFrameTimer);
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

double MainWindow::Now() const
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count();
}

Point MainWindow::ToArt(POINT client) const noexcept
{
    return {client.x / scale_, client.y / scale_};
}

Point MainWindow::ScreenToArt(LPARAM lParam) const noexcept
{
    POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    ScreenToClient(window_, &point);
    if (point.x < 0 || point.y < 0) {
        return {-1, -1};
    }
    return ToArt(point);
}

Point MainWindow::CursorPoint() const noexcept
{
    POINT cursor{};
    if (!GetCursorPos(&cursor) || WindowFromPoint(cursor) != window_) {
        return {-1, -1};
    }
    ScreenToClient(window_, &cursor);
    return ToArt(cursor);
}

void MainWindow::ApplyScale(UINT dpi)
{
    refreshAll_ = true;
    scale_ = ScaleForDpi(dpi);

    if (bitmap_) {
        SelectObject(memoryDc_, previousBitmap_);
        DeleteObject(bitmap_);
    }
    bitmap_ = CreateCanvasBitmap(art_.Width() * scale_, art_.Height() * scale_, &bits_);
    previousBitmap_ = SelectObject(memoryDc_, bitmap_);

    DeleteObject(arabicFont_);
    arabicFont_ = CreateFontW(-6 * scale_, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, ARABIC_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

static int ShowTaskPrompt(HWND owner, const TaskPrompt& request)
{
    if (request.kind == PromptKind::Driver)
        return MessageBoxW(owner, request.text.c_str(), L"KanonFix - Driver review",
                           MB_YESNOCANCEL | MB_DEFBUTTON2 | MB_ICONQUESTION);
    if (request.kind == PromptKind::Iso)
        return MessageBoxW(owner, request.text.c_str(), L"KanonFix - Confirm source",
                           MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING);
    const TASKDIALOG_BUTTON choices[] = {
        {kRecoveryChoice, L"Windows 11 Recovery  /  استرداد ويندوز\n"
                   L"Open Settings. Under Fix problems using Windows Update, select Reinstall now to keep apps, files and settings. Avoid Reset PC.\n"
                   L"اختر إعادة التثبيت الآن من إصلاح المشكلات باستخدام تحديث ويندوز. تجنب إعادة ضبط الكمبيوتر."},
        {kMediaChoice, L"Use a mounted ISO  /  إصلاح من نسخة محلية\n"
                L"Run DISM with a matching Windows image instead of downloading repair files.\n"
                L"استخدم نسخة رسمية مطابقة ومركبة كمصدر للإصلاح."}
    };
    const auto prompt = request.text +
        L"Back up files, use stable power and wait for updates to finish. Recovery needs internet.\n"
        L"احفظ نسخة احتياطية وانتظر استقرار الكهرباء وانتهاء التحديثات. الاسترداد يحتاج إنترنت.";
    TASKDIALOGCONFIG config{};
    config.hwndParent = owner;
    config.cbSize = sizeof(config);
    config.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    config.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    config.pszWindowTitle = L"KanonFix - Windows Update Repair";
    config.pszMainInstruction = L"Choose a repair method  /  اختر طريقة الإصلاح";
    config.pszContent = prompt.c_str();
    config.cButtons = 2;
    config.pButtons = choices;
    config.nDefaultButton = IDCANCEL;
    int choice = IDCANCEL;
    if (FAILED(TaskDialogIndirect(&config, &choice, nullptr, nullptr))) return 0;
    return choice;
}

void MainWindow::Frame()
{
    if (auto request = runner_.TakePrompt()) {
        if (IsIconic(window_)) ShowWindow(window_, SW_RESTORE);
        runner_.Answer(ShowTaskPrompt(window_, *request));
    }
    const double now = Now();
    const bool hidden = IsIconic(window_);
    const UINT interval = hidden ? 250 : (console_.IsBusy() || console_.Animating() ? kFrameMilliseconds : 42);
    if (interval != frameInterval_) {
        SetTimer(window_, kFrameTimer, interval, nullptr);
        frameInterval_ = interval;
    }
    if (hidden || !bits_) {
        return;
    }
    console_.Update(now);
    console_.Hover(CursorPoint(), now);
    console_.Render(art_, now);
    const bool overlay = console_.ArabicText(now).has_value();
    refreshAll_ |= overlay;
    Upscale();
    previous_.CopyFrom(art_);
    previousHeight_ = std::max(156, 147 + console_.Reveal());
    refreshAll_ = overlay;
    DrawArabic(now);
    Present();
}

void MainWindow::Upscale()
{
    const int width = art_.Width() * scale_;
    const Rect lcd = layout::kLcd;
    for (int y = 0; y < std::max(156, 147 + console_.Reveal()); ++y) {
        for (int x = 0; x < art_.Width(); ++x) {
            const Rgba color = art_.Pixel(x, y);
            if (!refreshAll_ && y < previousHeight_) {
                const auto old = previous_.Pixel(x, y);
                if (old.r == color.r && old.g == color.g && old.b == color.b && old.a == color.a) continue;
            }
            const bool grid = lcd.Contains({x, y});
            const std::uint32_t plain = Premultiplied(color);
            const std::uint32_t shaded = grid ? Premultiplied(color, kLcdGridShade) : plain;
            for (int sy = 0; sy < scale_; ++sy) {
                std::uint32_t* row = bits_ + static_cast<size_t>(y * scale_ + sy) * width + static_cast<size_t>(x) * scale_;
                const bool lastRow = sy == scale_ - 1;
                for (int sx = 0; sx < scale_; ++sx) {
                    row[sx] = (lastRow || sx == scale_ - 1) ? shaded : plain;
                }
            }
        }
    }
}

void MainWindow::DrawArabic(double now)
{
    const auto overlay = console_.ArabicText(now);
    if (!overlay) {
        return;
    }
    const Rect area = overlay->area;
    RECT bounds{area.x * scale_ + scale_, area.y * scale_ + scale_ / 2, area.Right() * scale_ - scale_, area.Bottom() * scale_};

    if (const auto tooltip = console_.TooltipBounds(now)) {
        ExcludeClipRect(memoryDc_, tooltip->x * scale_, tooltip->y * scale_, tooltip->Right() * scale_, tooltip->Bottom() * scale_);
    }
    const HGDIOBJ previousFont = SelectObject(memoryDc_, arabicFont_);
    SetBkMode(memoryDc_, TRANSPARENT);
    SetTextColor(memoryDc_, RGB(palette::kInk.r, palette::kInk.g, palette::kInk.b));
    DrawTextW(memoryDc_, overlay->text.data(), static_cast<int>(overlay->text.size()), &bounds,
              DT_RIGHT | DT_WORDBREAK | DT_RTLREADING | DT_NOPREFIX);
    SelectObject(memoryDc_, previousFont);
    SelectClipRgn(memoryDc_, nullptr);
    GdiFlush();

    const int width = art_.Width() * scale_;
    for (int y = area.y * scale_; y < area.Bottom() * scale_; ++y) {
        for (int x = area.x * scale_; x < area.Right() * scale_; ++x) {
            bits_[static_cast<size_t>(y) * width + x] |= 0xFF000000;
        }
    }
}

void MainWindow::Present()
{
    SIZE size{art_.Width() * scale_, std::max(156, 147 + console_.Reveal()) * scale_};
    if (console_.Animating() && console_.Expanded()) {
        RECT bounds{};
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (GetWindowRect(window_, &bounds) && GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor)) {
            const int y = std::max<int>(monitor.rcWork.top, monitor.rcWork.bottom - size.cy);
            if (bounds.top > y) SetWindowPos(window_, nullptr, bounds.left, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    POINT origin{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(window_, nullptr, nullptr, &size, memoryDc_, &origin, 0, &blend, ULW_ALPHA);
}

LRESULT MainWindow::HitTest(LPARAM lParam)
{
    const Point point = ScreenToArt(lParam);
    if (console_.DrawerHit(point)) return HTCLIENT;
    if (console_.HitTest(point).control != Control::None) {
        return HTCLIENT;
    }
    return art_.Pixel(point.x, point.y).a > 0 ? HTCAPTION : HTTRANSPARENT;
}

void MainWindow::OnKey(WPARAM key)
{
    Control control = Control::None;
    switch (key) {
    case VK_F2:
        console_.ShowGuide();
        Frame();
        return;
    case VK_TAB:
        console_.ToggleDrawer();
        Frame();
        return;
    case VK_HOME:
        console_.ScrollDrawer(-256);
        return;
    case VK_UP:
        if (console_.GuideOpen()) { console_.ScrollDrawer(-1); return; }
        control = Control::Up;
        break;
    case VK_DOWN:
        if (console_.GuideOpen()) { console_.ScrollDrawer(1); return; }
        control = Control::Down;
        break;
    case VK_LEFT:
        control = Control::Left;
        break;
    case VK_RIGHT:
        control = Control::Right;
        break;
    case 'Z':
    case VK_SPACE:
        control = Control::ButtonA;
        break;
    case 'X':
    case VK_F1:
        control = Control::ButtonB;
        break;
    case VK_RETURN:
        control = Control::Start;
        break;
    case 'Q':
    case VK_PRIOR:
        control = Control::ShoulderLeft;
        break;
    case 'E':
    case VK_NEXT:
        control = Control::ShoulderRight;
        break;
    case VK_ESCAPE:
        console_.Escape();
        return;
    default:
        return;
    }
    console_.Press(control, Now());
}

void MainWindow::ShowMenu(POINT screen)
{
    const HMENU menu = CreatePopupMenu();
    const bool hasLog = !runner_.LastLogPath().empty();
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"KanonFix " KANONFIX_VERSION_TEXT);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (hasLog ? 0 : MF_GRAYED), kOpenLog, L"Open last log");
    AppendMenuW(menu, MF_STRING | (runner_.Snapshot().reportsReady ? 0 : MF_GRAYED), kReports, L"Show reports (TXT, HTML, JSON)");
    const UINT idleOnly = console_.IsBusy() ? MF_GRAYED : 0;
    AppendMenuW(menu, MF_STRING | idleOnly, kRecall, L"Reload previous checks (review only)");
    AppendMenuW(menu, MF_STRING | idleOnly, kRecovery, L"Open Windows System Restore...");
    AppendMenuW(menu, MF_STRING | idleOnly, kRoutine, L"Routine repair / إصلاح روتيني");
    AppendMenuW(menu, MF_STRING | idleOnly, kUpdateRepair, L"Windows Update repair / إصلاح التحديثات");
    AppendMenuW(menu, MF_STRING | idleOnly, kDeepScan, L"Full scan + auto-repair");
    AppendMenuW(menu, MF_STRING | idleOnly, kScanOnly, L"Scan only (disable auto-repair)");
    AppendMenuW(menu, MF_STRING | idleOnly, kClearTicks, L"Untick everything");
    AppendMenuW(menu, MF_STRING | idleOnly | (runner_.AutoRepair() ? MF_CHECKED : 0), kAutoRepair, L"Auto-repair Windows files (DISM / SFC)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (topmost_ ? MF_CHECKED : 0), kAlwaysOnTop, L"Always on top");
    AppendMenuW(menu, MF_STRING, kMinimize, L"Minimize");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (console_.IsBusy() ? 0 : MF_GRAYED), kStop, L"Stop tasks");
    AppendMenuW(menu, MF_STRING, kExit, L"Exit");

    SetForegroundWindow(window_);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, window_, nullptr);
    DestroyMenu(menu);

    switch (command) {
    case kReports: {
        auto path = runner_.LastLogPath();
        if (path.empty()) break;
        const auto message = L"Saved next to this log:\n" + path.wstring() + L"\n\nOpen the text summary?";
        if (MessageBoxW(window_, message.c_str(), kTitle, MB_YESNO) == IDYES) OpenLastLog(true);
        break;
    }
    case kOpenLog:
        OpenLastLog();
        break;
    case kRecall:
        console_.RecallChecks(Now());
        break;
    case kRecovery: {
        auto wizard = paths::SystemDirectory() / L"rstrui.exe";
        STARTUPINFOW start{};
        start.cb = sizeof(start);
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(wizard.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, wizard.parent_path().c_str(), &start, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        } else MessageBoxW(window_, L"System Restore is unavailable.", kTitle, MB_OK | MB_ICONWARNING);
        break;
    }
    case kUpdateRepair:
        console_.SelectUpdateRepair();
        break;
    case kScanOnly:
    case kDeepScan:
        runner_.SetAutoRepair(command == kDeepScan);
        console_.SelectScan();
        break;
    case kRoutine:
        console_.SelectRoutine();
        break;
    case kClearTicks:
        console_.ClearSelection();
        break;
    case kAutoRepair:
        runner_.SetAutoRepair(!runner_.AutoRepair());
        break;
    case kAlwaysOnTop:
        topmost_ = !topmost_;
        SetWindowPos(window_, topmost_ ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        break;
    case kMinimize:
        ShowWindow(window_, SW_MINIMIZE);
        break;
    case kStop:
        runner_.Cancel();
        break;
    case kExit:
        PostMessageW(window_, WM_CLOSE, 0, 0);
        break;
    default:
        break;
    }
}

void MainWindow::OpenLastLog(bool summary) const
{
    // Opened with the user's own rights: an elevated ShellExecute would run whatever program the
    // user's registry associates with .log files as administrator.
    auto log = runner_.LastLogPath();
    if (summary && !log.empty()) log.replace_extension(L".txt");
    const UniqueHandle userToken = UnelevatedUserToken();
    if (log.empty() || !userToken) {
        return;
    }
    const std::wstring notepad = (paths::SystemDirectory() / L"notepad.exe").wstring();
    std::wstring commandLine = paths::Quoted(notepad) + L" " + paths::Quoted(log);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    if (CreateProcessWithTokenW(userToken.Get(), 0, notepad.c_str(), commandLine.data(), 0, nullptr, nullptr, &startup, &info)) {
        CloseHandle(info.hThread);
        CloseHandle(info.hProcess);
    }
}

bool MainWindow::ConfirmClose()
{
    if (!console_.IsBusy()) {
        return true;
    }
    const auto state = runner_.Snapshot();
    if (state.cleanup || state.mediaRepair) {
        if (MessageBoxW(window_, L"Request cancellation? Active ISO or component cleanup commands finish first. Close any repair prompt too.",
                        kTitle, MB_YESNO | MB_ICONWARNING) == IDYES) runner_.Cancel();
        return false;
    }
    const int answer = MessageBoxW(window_, L"Tasks are still running. Stop them and exit?", kTitle, MB_YESNO | MB_ICONWARNING);
    if (answer != IDYES) {
        return false;
    }
    runner_.Cancel();
    const auto after = runner_.Snapshot();
    return !after.cleanup && !after.mediaRepair;
}

void MainWindow::SetPixelIcon()
{
    std::uint32_t* pixels = nullptr;
    const HBITMAP color = CreateCanvasBitmap(kIconSize, kIconSize, &pixels);
    const HBITMAP mask = CreateBitmap(kIconSize, kIconSize, 1, 1, nullptr);
    if (!color || !mask) {
        DeleteObject(color);
        DeleteObject(mask);
        return;
    }

    Canvas sprite(8, 8);
    sprites::Draw(sprite, sprites::Icon(TaskIcon::Grass), sprites::IconTint(TaskTint::Grass), {0, 0});
    constexpr int cell = kIconSize / 8;
    for (int y = 0; y < kIconSize; ++y) {
        for (int x = 0; x < kIconSize; ++x) {
            pixels[y * kIconSize + x] = Premultiplied(sprite.Pixel(x / cell, y / cell));
        }
    }

    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    icon_ = CreateIconIndirect(&info);
    DeleteObject(color);
    DeleteObject(mask);
    if (icon_) {
        SendMessageW(window_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon_));
        SendMessageW(window_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon_));
    }
}

}
