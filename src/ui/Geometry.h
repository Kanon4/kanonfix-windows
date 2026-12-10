#pragma once

#include <algorithm>

namespace kf::ui {

struct Point {
    int x = 0;
    int y = 0;
};

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    [[nodiscard]] constexpr int Right() const noexcept { return x + width; }
    [[nodiscard]] constexpr int Bottom() const noexcept { return y + height; }

    [[nodiscard]] constexpr bool Contains(Point point) const noexcept
    {
        return point.x >= x && point.x < Right() && point.y >= y && point.y < Bottom();
    }

    [[nodiscard]] constexpr Rect Offset(int dx, int dy) const noexcept { return {x + dx, y + dy, width, height}; }

    [[nodiscard]] constexpr Rect Inflate(int amount) const noexcept
    {
        return {x - amount, y - amount, width + 2 * amount, height + 2 * amount};
    }
};

[[nodiscard]] inline bool InsideRoundRect(const Rect& rect, int radius, double px, double py) noexcept
{
    if (px < rect.x || px > rect.Right() || py < rect.y || py > rect.Bottom()) {
        return false;
    }
    const double nearestX = std::clamp(px, static_cast<double>(rect.x + radius), static_cast<double>(rect.Right() - radius));
    const double nearestY = std::clamp(py, static_cast<double>(rect.y + radius), static_cast<double>(rect.Bottom() - radius));
    const double dx = px - nearestX;
    const double dy = py - nearestY;
    return dx * dx + dy * dy <= static_cast<double>(radius) * radius;
}

}
