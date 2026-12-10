#pragma once

#include "ui/Color.h"
#include "ui/Geometry.h"

#include <span>
#include <vector>

namespace kf::ui {

class Canvas {
public:
    Canvas(int width, int height);

    [[nodiscard]] int Width() const noexcept { return width_; }
    [[nodiscard]] int Height() const noexcept { return height_; }
    [[nodiscard]] Rgba Pixel(int x, int y) const noexcept;
    [[nodiscard]] std::span<const Rgba> Pixels() const noexcept { return pixels_; }

    void Clear(Rgba color = {}) noexcept;
    void CopyFrom(const Canvas& source) noexcept;

    void Set(int x, int y, Rgba color) noexcept;
    void Blend(int x, int y, Rgba color) noexcept;
    void Paint(int x, int y, Rgba color) noexcept;

    void FillRect(const Rect& rect, Rgba color) noexcept;
    void FillRoundRect(const Rect& rect, int radius, Rgba color) noexcept;
    void FillEllipse(const Rect& bounds, Rgba color) noexcept;
    void DashedFrame(const Rect& rect, Rgba color) noexcept;

private:
    [[nodiscard]] bool InBounds(int x, int y) const noexcept { return x >= 0 && y >= 0 && x < width_ && y < height_; }

    int width_;
    int height_;
    std::vector<Rgba> pixels_;
};

}
