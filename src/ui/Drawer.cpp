#include "ui/Console.h"
#include "ui/PixelFont.h"
#include "platform/Paths.h"
#include <algorithm>
#include <cctype>
#include <array>
#include <cmath>
#include <format>

namespace kf::ui {
namespace {
constexpr int top = 144;
constexpr int travel = 117;
constexpr Rect grip{119, 131, 98, 16};
constexpr Rect panel{46, top, 244, travel};
constexpr std::array<std::string_view, 5> tabs{"VITALS", "PLAN", "RESULT", "DETAIL", "GUIDE"};
using namespace palette;
void Chevron(Canvas &canvas, int x, int y, bool up, Rgba color) {
    for (int i = -6; i <= 6; ++i) {
        const auto dy = up ? std::abs(i) : 6 - std::abs(i);
        canvas.FillRect({x + i, y + dy, 1, 3}, color);
    }
}
ULONGLONG Ticks(FILETIME t) {
    return (static_cast<ULONGLONG>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}
} // namespace

void Console::UpdateDrawer(double now, double elapsed) {
    drawer_ = std::clamp(drawer_ + (expanded_ ? 1 : -1) * elapsed / 0.42, 0.0, 1.0);
    if (!expanded_ || now < nextSample_)
        return;
    nextSample_ = now + 1;
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        const auto total = Ticks(kernel) + Ticks(user);
        const auto delta = total - lastTotal_;
        const auto free = Ticks(idle) - lastIdle_;
        if (lastTotal_ && delta && free <= delta)
            cpu_ = static_cast<int>((delta - free) * 100 / delta);
        lastTotal_ = total;
        lastIdle_ = Ticks(idle);
    }
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory))
        ram_ = memory.dwMemoryLoad;
    ULARGE_INTEGER available{}, size{};
    const auto drive = paths::SystemDrive() + L"\\";
    if (GetDiskFreeSpaceExW(drive.c_str(), &available, &size, nullptr) && size.QuadPart)
        disk_ = static_cast<int>(100 - 100 * available.QuadPart / size.QuadPart);
}

int Console::Reveal() const noexcept {
    return static_cast<int>(std::round(travel * drawer_ * drawer_ * (3 - 2 * drawer_)));
}

bool Console::DrawerHit(Point p) const {
    return grip.Contains(p) || (p.y < top + Reveal() && panel.Contains(p));
}

void Console::DrawerClick(Point p) {
    if (grip.Contains(p)) {
        ToggleDrawer();
        return;
    }
    if (drawer_ < 1)
        return;
    if (p.y < 171 && p.x >= 56 && p.x < 280) {
        tab_ = (p.x - 56) / 45;
        offset_ = 0;
    } else if (p.x > 261)
        ScrollDrawer(p.y < 209 ? -1 : 1);
}

void Console::ScrollDrawer(int direction) {
    offset_ = std::clamp(offset_ + direction, 0, std::max(0, ItemCount() - (tab_==4 ? 1 : 6)));
}

int Console::ItemCount() const {
    if (tab_ == 4) return static_cast<int>(snapshot_.guides.size());
    if (tab_ == 1)
        return static_cast<int>(CheckedCount());
    if (tab_ == 2)
        return static_cast<int>(std::ranges::count_if(snapshot_.statuses, [](auto s) { return s != TaskStatus::Idle; }));
    if (tab_ == 3)
        return static_cast<int>(snapshot_.findings.size());
    return 0;
}

std::optional<OverlayText> Console::ArabicText(double now) const
{
    if (popup_.IsOpen()) return popup_.ArabicText(now);
    if (GuideOpen() && drawer_ == 1 && offset_ < ItemCount())
        return OverlayText{{panel.x + 14, top + 74, 214, 27}, snapshot_.guides[offset_].arabic};
    return std::nullopt;
}

void Console::RenderDrawer(Canvas &canvas) const {
    canvas.FillRoundRect({69, 134, 198, 4}, 2, kPadShadow);
    canvas.FillRoundRect({122, 132, 92, 15}, 5, kOutline);
    canvas.FillRoundRect({124, 133, 88, 12}, 4, kButtonShadow);
    canvas.FillRoundRect({124, 133, 88, 10}, 4, kButton);
    for (int i = 0; i < 3; ++i) {
        canvas.FillRect({135 + 4 * i, 136, 2, 5}, kButtonShadow);
        canvas.FillRect({191 + 4 * i, 136, 2, 5}, kButtonShadow);
    }
    Chevron(canvas, 168, 134, expanded_, kPaper);
    const auto visible = Reveal();
    if (visible == 0)
        return;
    // Slide the entire tray behind the shell, clipping the hidden rows at the slot.
    Canvas &tray = tray_;
    tray.Clear();
    tray.FillRoundRect({0, -6, 244, 123}, 12, kPadShadow);
    tray.FillRoundRect({2, -6, 240, 120}, 11, kShoulderShadow);
    tray.FillRoundRect({2, -6, 240, 116}, 10, kBody);
    tray.FillRoundRect({6, 4, 232, 103}, 7, kPad);
    tray.FillRect({10, 8, 224, 15}, kInk);
    for (int i = 0; i < 5; ++i) {
        auto x = 10 + 45 * i;
        if (i == tab_)
            tray.FillRect({x, 8, 44, 15}, kButton);
        font::Print(tray, tabs[i], x + (44 - font::TextWidth(tabs[i])) / 2, 12, i == tab_ ? kWhite : kBody);
    }
    tray.FillRect({10, 25, 224, 77}, kLcd[3]);
    const auto ink = kLcd[0];
    if (tab_ == 0) {
        const std::array names{"CPU", "RAM", "DISK"};
        const std::array stats{cpu_, ram_, disk_};
        for (int i = 0; i < 3; ++i) {
            const int y = 32 + 14 * i;
            font::Print(tray, names[i], 17, y, ink);
            for (int j = 0; j < 24; ++j)
                tray.FillRect({51 + j * 6, y, 5, 7}, j * 100 < stats[i] * 24 ? ink : kLcd[2]);
            font::Print(tray, stats[i] < 0 ? "--" : std::format("{}%", stats[i]), 202, y, ink);
        }
        tray.FillRect({16, 73, 212, 1}, kLcd[2]);
        font::Print(tray, online_ ? "NET ONLINE" : "NET OFFLINE", 17, 78, ink);
        font::Print(tray, runner_.AutoRepair() ? "AUTO REPAIR ON" : "AUTO REPAIR OFF", 134, 78, ink);
        font::Print(tray,
                    snapshot_.running          ? "RUNNING - SEE RESULT"
                    : snapshot_.advice.empty() ? "CHECK YOUR PLAN BEFORE START"
                                               : snapshot_.advice.substr(0, 35),
                    17, 90, ink);
    } else if (tab_ == 4) {
        const int count = ItemCount();
        if (offset_ >= count) {
            font::Print(tray, snapshot_.running ? "CHECKING..." : "NO ALERTS TO EXPLAIN", 17, 50, ink);
        } else {
            const auto& guide = snapshot_.guides[offset_];
            font::Print(tray, guide.title.substr(0,24), 15, 28, ink);
            const auto page = std::format("{}/{}",offset_ + 1,count);
            font::Print(tray, page, 211-font::TextWidth(page), 28, ink);
            const auto detail = guide.detail.size() > 33 ? guide.detail.substr(0,30) + "..." : guide.detail;
            font::Print(tray, detail, 15, 37, ink);
            tray.FillRect({15,46,197,1}, kLcd[2]);
            std::string text = guide.english;
            std::ranges::transform(text, text.begin(), [](unsigned char c){ return static_cast<char>(std::toupper(c)); });
            for (int row = 0; row < 3 && !text.empty(); ++row) {
                auto split = text.size() <= 33 ? text.size() : text.rfind(' ',33);
                if (split == std::string::npos) split = 33;
                font::Print(tray,text.substr(0,split),15,49+row*8,ink);
                text.erase(0,split);
                if (text.starts_with(' ')) text.erase(0,1);
            }
            Chevron(tray,223,31,true,offset_ ? ink : kLcd[2]);
            Chevron(tray,223,61,false,offset_+1<count ? ink : kLcd[2]);
            tray.FillRect({14,73,215,1}, kLcd[2]);
        }
    } else {
        const auto count = ItemCount();
        const auto skip = std::min(offset_, std::max(0, count - 6));
        int pos = 0;
        for (size_t i = 0; i < (tab_ == 3 ? snapshot_.findings.size() : catalog_.size()); ++i) {
            std::string line;
            if (tab_ == 1) {
                if (!checked_[i])
                    continue;
                const auto &task = catalog_[i].info;
                const bool read = IsCheck(task);
                line = std::format("{:9} {}", task.label, IsLocked(i) ? "OFFLINE - SKIP" : read ? "CHECK" : "CHANGE");
            } else if (tab_ == 2) {
                const auto status = snapshot_.statuses[i];
                if (status == TaskStatus::Idle)
                    continue;
                line = std::format("{:8} {:7} {}", catalog_[i].info.label, StatusName(status), snapshot_.summaries[i]);
            } else
                line = snapshot_.findings[i];
            const int row = pos++ - skip;
            if (row < 0)
                continue;
            if (row >= 6)
                break;
            for (char& ch : line) {
                const auto value = static_cast<unsigned char>(ch);
                ch = value > 126 ? '?' : static_cast<char>(std::toupper(value));
            }
            font::Print(tray, line.substr(0, 32), 16, 29 + row * 10, ink);
        }
        if (!count)
            font::Print(tray, tab_ == 1 ? "NO TASKS SELECTED" : "RUN A CHECK TO SEE DATA", 18, 48, ink);
        if (count > 6) {
            Chevron(tray, 223, 32, true, skip ? ink : kLcd[2]);
            Chevron(tray, 223, 76, false, skip + 6 < count ? ink : kLcd[2]);
            tray.FillRect({222, 45, 3, 27}, kLcd[2]);
            tray.FillRect({222, 45 + skip * 21 / (count - 6), 3, 6}, ink);
        }
        tray.FillRect({15, 89, 213, 1}, kLcd[2]);
        const auto seconds = snapshot_.Elapsed(GetTickCount64()) / 1000;
        std::string note = "FULL TEXT IN LOG";
        if (tab_ == 1) {
            note = IsRoutineSelection() ? "ROUTINE REPAIR" : "REVIEW BEFORE START";
            for (size_t i = 0; i < catalog_.size(); ++i) {
                if (!checked_[i]) continue;
                if (catalog_[i].info.label == "WU FIX") {
                    note = "RECOVERY OR MOUNTED ISO";
                    break;
                }
                if (!catalog_[i].info.repairs.front().empty()) {
                    if (IsRoutineSelection()) note = runner_.AutoRepair() ? "ROUTINE REPAIR / AUTO ON" : "ROUTINE REPAIR / AUTO OFF";
                    else note = runner_.AutoRepair() ? "AUTO REPAIR ON" : "AUTO REPAIR OFF";
                }
            }
        } else if (tab_ == 2) {
            note = std::format("{} FAIL / {} WARN / {:02}:{:02}", snapshot_.failures, snapshot_.warnings,
                               seconds / 60, seconds % 60);
        }
        font::Print(tray, note.substr(0, 28), 16, 93, ink);
        const auto pager = std::format("{}/{}", std::min(count, skip + 6), count);
        font::Print(tray, pager, 229 - font::TextWidth(pager), 93, ink);
    }
    for (int y = 0; y < visible; ++y)
        for (int x = 0; x < 244; ++x) {
            const auto color = tray.Pixel(x, travel - visible + y);
            if (color.a)
                canvas.Set(panel.x + x, top + y, color);
        }
}
} // namespace kf::ui
