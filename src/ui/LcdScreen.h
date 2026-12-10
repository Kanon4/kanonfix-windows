#pragma once

#include "ui/Canvas.h"

#include <optional>
#include <string>

namespace kf::ui {

struct LcdContent {
    std::string corner;
    bool online = false;
    std::string title;
    std::string value;
    std::string detail;
    std::optional<int> progress;
    std::string message;
    std::string subMessage;
    bool blink = false;
};

class LcdScreen {
public:
    static constexpr int kWidth = 112;
    static constexpr int kHeight = 84;

    void Advance(double seconds, bool busy) noexcept;
    void Render(Canvas& canvas, Point origin, const LcdContent& content, double now) const;

private:
    double angle_ = 0.0;
};

}
