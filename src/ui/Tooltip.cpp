#include "ui/Tooltip.h"

#include "ui/PixelFont.h"

#include <algorithm>

namespace kf::ui {

namespace {

constexpr int kPadding = 3;
constexpr int kCursorGapX = 6;
constexpr int kCursorGapY = 10;
constexpr int kShadowOffset = 1;
constexpr double kGrowSeconds = 0.06;
constexpr Rgba kBackground = Hex(0x1d1d24);
constexpr Rgba kBorder = Hex(0xfff8dc);
constexpr Rgba kText = Hex(0xfff8dc);
constexpr Rgba kShadow = Hex(0x000000, 90);

}

void Tooltip::Track(const TooltipTarget& target, Point cursor, double now)
{
    if (target.text != target_.text) {
        target_ = target;
        hoverSince_ = now;
        dismissed_ = false;
    }
    cursor_ = cursor;
}

double Tooltip::ShownFor(double now) const noexcept
{
    return now - hoverSince_ - target_.delay;
}

std::vector<std::string_view> Tooltip::Lines() const
{
    const std::string_view text = target_.text;
    std::vector<std::string_view> lines;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t end = std::min(text.find('\n', start), text.size());
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

std::optional<Rect> Tooltip::Bounds(int canvasWidth, int canvasHeight, double now) const
{
    if (target_.text.empty() || dismissed_ || ShownFor(now) < 0.0) {
        return std::nullopt;
    }

    const std::vector<std::string_view> lines = Lines();
    int textWidth = 0;
    for (const std::string_view line : lines) {
        textWidth = std::max(textWidth, font::TextWidth(line));
    }
    const int width = textWidth + 2 * kPadding;
    const int height = static_cast<int>(lines.size()) * font::kLineHeight - 2 + 2 * kPadding;

    int x = cursor_.x + kCursorGapX;
    int y = cursor_.y + kCursorGapY;
    if (x + width > canvasWidth) {
        x = std::max(0, cursor_.x - kCursorGapX - width);
    }
    if (y + height > canvasHeight) {
        y = std::max(0, cursor_.y - kCursorGapY / 2 - height);
    }
    return Rect{x, y, width + kShadowOffset, height + kShadowOffset};
}

void Tooltip::Render(Canvas& canvas, double now) const
{
    const auto bounds = Bounds(canvas.Width(), canvas.Height(), now);
    if (!bounds) {
        return;
    }
    const Rect box{bounds->x, bounds->y, bounds->width - kShadowOffset, bounds->height - kShadowOffset};

    if (ShownFor(now) < kGrowSeconds) {
        canvas.FillRect({box.x, box.y + box.height / 2 - 1, box.width, 2}, kBorder);
        return;
    }

    canvas.FillRect(box.Offset(kShadowOffset, kShadowOffset), kShadow);
    canvas.FillRect(box, kBorder);
    canvas.FillRect(box.Inflate(-1), kBackground);
    int lineTop = box.y + kPadding;
    for (const std::string_view line : Lines()) {
        font::Print(canvas, line, box.x + kPadding, lineTop, kText);
        lineTop += font::kLineHeight;
    }
}

}
