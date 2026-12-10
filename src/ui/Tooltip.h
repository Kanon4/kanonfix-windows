#pragma once

#include "ui/Canvas.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kf::ui {

struct TooltipTarget {
    std::string text;
    double delay = 0.6;
};

class Tooltip {
public:
    void Track(const TooltipTarget& target, Point cursor, double now);
    void Dismiss() noexcept { dismissed_ = true; }
    void Render(Canvas& canvas, double now) const;

    [[nodiscard]] std::optional<Rect> Bounds(int canvasWidth, int canvasHeight, double now) const;

private:
    [[nodiscard]] double ShownFor(double now) const noexcept;
    [[nodiscard]] std::vector<std::string_view> Lines() const;

    TooltipTarget target_;
    Point cursor_{};
    double hoverSince_ = 0.0;
    bool dismissed_ = false;
};

}
