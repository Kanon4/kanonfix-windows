#pragma once

#include "core/Task.h"
#include "ui/Canvas.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kf::ui {

struct OverlayText {
    Rect area;
    std::wstring_view text;
};

class HelpPopup {
public:
    void Open(const TaskInfo& task, double now);
    void Close() noexcept { task_ = nullptr; }

    [[nodiscard]] bool IsOpen() const noexcept { return task_ != nullptr; }
    [[nodiscard]] std::optional<OverlayText> ArabicText(double now) const;

    void Render(Canvas& canvas, double now, bool online) const;

private:
    [[nodiscard]] double TypingStart() const noexcept;
    [[nodiscard]] double ArabicStart() const noexcept;
    [[nodiscard]] size_t TypedCharacters(double now) const noexcept;
    [[nodiscard]] size_t TotalCharacters() const noexcept;

    void RenderGrowing(Canvas& canvas, double elapsed) const;
    void RenderFrame(Canvas& canvas) const;
    void RenderEnglish(Canvas& canvas, double now) const;
    void RenderTags(Canvas& canvas, bool online) const;

    const TaskInfo* task_ = nullptr;
    double openedAt_ = 0.0;
    std::vector<std::string> lines_;
};

}
