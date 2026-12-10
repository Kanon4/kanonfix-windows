#include "ui/HelpPopup.h"

#include "ui/Layout.h"
#include "ui/PixelFont.h"
#include "ui/Sprites.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace kf::ui {

namespace {

struct GrowStep {
    double width;
    double height;
};

constexpr std::array<GrowStep, 5> kGrowSteps = {{{0.1, 0.05}, {0.6, 0.15}, {1.12, 0.25}, {0.95, 1.1}, {1.0, 1.0}}};
constexpr double kStepSeconds = 0.07;
constexpr double kCharactersPerSecond = 110.0;
constexpr double kArabicDelay = 0.15;
constexpr size_t kWrapColumns = 26;
constexpr size_t kMaxLines = 4;

constexpr int kTitleHeight = 12;
constexpr int kTextLeft = 6;
constexpr int kTextTop = 17;
constexpr int kTagsTop = 61;
constexpr Rect kArabicArea{6, 73, 160, 29};

constexpr std::string_view kInternetTag = "NEEDS INTERNET";
constexpr std::string_view kRestartTag = "RESTART";

std::vector<std::string> WrapWords(std::string_view text)
{
    std::vector<std::string> lines(1);
    size_t start = 0;
    while (start < text.size() && lines.size() <= kMaxLines) {
        size_t end = text.find(' ', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        const std::string_view word = text.substr(start, end - start);
        if (!lines.back().empty() && lines.back().size() + 1 + word.size() > kWrapColumns) {
            lines.emplace_back();
        }
        if (!lines.back().empty()) {
            lines.back() += ' ';
        }
        lines.back() += word;
        start = end + 1;
    }
    if (lines.size() > kMaxLines) {
        lines.resize(kMaxLines);
    }
    return lines;
}

int TagWidth(std::string_view label)
{
    return font::TextWidth(label) + 4;
}

void DrawTag(Canvas& canvas, std::string_view label, int x, int y, Rgba fill)
{
    const Rect tag{x, y, TagWidth(label), 9};
    canvas.FillRect(tag, palette::kOutline);
    canvas.FillRect(tag.Inflate(-1), fill);
    font::Print(canvas, label, x + 2, y + 1, palette::kInk);
}

}

void HelpPopup::Open(const TaskInfo& task, double now)
{
    task_ = &task;
    openedAt_ = now;
    lines_ = WrapWords(task.helpEnglish);
}

double HelpPopup::TypingStart() const noexcept
{
    return openedAt_ + kGrowSteps.size() * kStepSeconds;
}

double HelpPopup::ArabicStart() const noexcept
{
    return TypingStart() + TotalCharacters() / kCharactersPerSecond + kArabicDelay;
}

size_t HelpPopup::TotalCharacters() const noexcept
{
    size_t total = 0;
    for (const std::string& line : lines_) {
        total += line.size();
    }
    return total;
}

size_t HelpPopup::TypedCharacters(double now) const noexcept
{
    const double elapsed = std::max(0.0, now - TypingStart());
    return std::min(TotalCharacters(), static_cast<size_t>(elapsed * kCharactersPerSecond));
}

std::optional<OverlayText> HelpPopup::ArabicText(double now) const
{
    if (!IsOpen() || now < ArabicStart()) {
        return std::nullopt;
    }
    return OverlayText{kArabicArea.Offset(layout::kPopup.x, layout::kPopup.y), task_->helpArabic};
}

void HelpPopup::Render(Canvas& canvas, double now, bool online) const
{
    if (!IsOpen()) {
        return;
    }
    canvas.FillRoundRect(layout::kFace, layout::kFaceRadius, Hex(0x000000, 110));

    const double elapsed = now - openedAt_;
    if (elapsed < kGrowSteps.size() * kStepSeconds) {
        RenderGrowing(canvas, elapsed);
        return;
    }
    RenderFrame(canvas);
    RenderEnglish(canvas, now);
    RenderTags(canvas, online);
}

void HelpPopup::RenderGrowing(Canvas& canvas, double elapsed) const
{
    const size_t step = std::min(kGrowSteps.size() - 1, static_cast<size_t>(elapsed / kStepSeconds));
    const Rect full = layout::kPopup;
    const int width = std::max(2, static_cast<int>(std::lround(full.width * kGrowSteps[step].width)));
    const int height = std::max(2, static_cast<int>(std::lround(full.height * kGrowSteps[step].height)));
    const Rect box{full.x + (full.width - width) / 2, full.y + (full.height - height) / 2, width, height};
    canvas.FillRect(box, palette::kOutline);
    canvas.FillRect(box.Inflate(-1), palette::kPaper);
}

void HelpPopup::RenderFrame(Canvas& canvas) const
{
    const Rect popup = layout::kPopup;
    canvas.FillRect(popup.Offset(3, 3), Hex(0x000000, 90));
    canvas.FillRect(popup, palette::kOutline);
    canvas.FillRect(popup.Inflate(-1), palette::kPaper);
    canvas.DashedFrame(popup.Inflate(-3), Hex(0xc9b98a));

    const Rect title{popup.x + 1, popup.y + 1, popup.width - 2, kTitleHeight};
    canvas.FillRect(title, palette::kInk);
    sprites::Draw(canvas, sprites::Icon(task_->icon), sprites::IconTint(task_->tint), {title.x + 3, title.y + 2});
    font::Print(canvas, task_->label, title.x + 14, title.y + 3, palette::kPaper);

    const Rect close{title.Right() - 11, title.y + 2, 9, 9};
    canvas.FillRect(close, palette::kButton);
    font::Print(canvas, "X", close.x + 2, close.y + 1, palette::kWhite);

    const Rect arabic = kArabicArea.Offset(popup.x, popup.y);
    canvas.FillRect(arabic.Inflate(1), Hex(0xe6dcb8));
    canvas.FillRect(arabic, palette::kPaper);
}

void HelpPopup::RenderEnglish(Canvas& canvas, double now) const
{
    const Rect popup = layout::kPopup;
    size_t remaining = TypedCharacters(now);
    int y = popup.y + kTextTop;
    for (const std::string& line : lines_) {
        const std::string_view visible = std::string_view(line).substr(0, std::min(remaining, line.size()));
        font::Print(canvas, visible, popup.x + kTextLeft, y, palette::kInk);
        if (remaining <= line.size()) {
            if (std::fmod(now, 0.5) < 0.25) {
                canvas.FillRect({popup.x + kTextLeft + static_cast<int>(visible.size()) * font::kAdvance, y, 5, 7}, palette::kInk);
            }
            return;
        }
        remaining -= line.size();
        y += font::kLineHeight;
    }
}

void HelpPopup::RenderTags(Canvas& canvas, bool online) const
{
    int x = layout::kPopup.x + kTextLeft;
    const int y = layout::kPopup.y + kTagsTop;
    if (task_->needsInternet) {
        DrawTag(canvas, kInternetTag, x, y, online ? palette::kTagOnline : palette::kTagOffline);
        x += TagWidth(kInternetTag) + 3;
    }
    if (task_->needsRestart) {
        DrawTag(canvas, kRestartTag, x, y, palette::kTagRestart);
    }
}

}
