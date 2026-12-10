#include "ui/Canvas.h"

#include <algorithm>

namespace kf::ui {

Canvas::Canvas(int width, int height)
    : width_(width), height_(height), pixels_(static_cast<size_t>(width) * static_cast<size_t>(height))
{
}

Rgba Canvas::Pixel(int x, int y) const noexcept
{
    return InBounds(x, y) ? pixels_[static_cast<size_t>(y) * width_ + x] : Rgba{};
}

void Canvas::Clear(Rgba color) noexcept
{
    std::ranges::fill(pixels_, color);
}

void Canvas::CopyFrom(const Canvas& source) noexcept
{
    if (source.width_ == width_ && source.height_ == height_) {
        std::ranges::copy(source.pixels_, pixels_.begin());
    }
}

void Canvas::Set(int x, int y, Rgba color) noexcept
{
    if (InBounds(x, y)) {
        pixels_[static_cast<size_t>(y) * width_ + x] = color;
    }
}

void Canvas::Blend(int x, int y, Rgba color) noexcept
{
    if (!InBounds(x, y) || color.a == 0) {
        return;
    }
    Rgba& target = pixels_[static_cast<size_t>(y) * width_ + x];
    const double sourceAlpha = color.a / 255.0;
    const double targetAlpha = target.a / 255.0 * (1.0 - sourceAlpha);
    const double alpha = sourceAlpha + targetAlpha;
    const auto channel = [&](std::uint8_t source, std::uint8_t destination) {
        return ToChannel((source * sourceAlpha + destination * targetAlpha) / alpha);
    };
    target = {channel(color.r, target.r), channel(color.g, target.g), channel(color.b, target.b), ToChannel(alpha * 255.0)};
}

void Canvas::Paint(int x, int y, Rgba color) noexcept
{
    if (color.a == 255) {
        Set(x, y, color);
    } else {
        Blend(x, y, color);
    }
}

void Canvas::FillRect(const Rect& rect, Rgba color) noexcept
{
    for (int y = rect.y; y < rect.Bottom(); ++y) {
        for (int x = rect.x; x < rect.Right(); ++x) {
            Paint(x, y, color);
        }
    }
}

void Canvas::FillRoundRect(const Rect& rect, int radius, Rgba color) noexcept
{
    for (int y = rect.y; y < rect.Bottom(); ++y) {
        for (int x = rect.x; x < rect.Right(); ++x) {
            if (InsideRoundRect(rect, radius, x + 0.5, y + 0.5)) {
                Paint(x, y, color);
            }
        }
    }
}

void Canvas::FillEllipse(const Rect& bounds, Rgba color) noexcept
{
    const double radiusX = bounds.width / 2.0;
    const double radiusY = bounds.height / 2.0;
    const double centerX = bounds.x + radiusX;
    const double centerY = bounds.y + radiusY;
    for (int y = bounds.y; y < bounds.Bottom(); ++y) {
        for (int x = bounds.x; x < bounds.Right(); ++x) {
            const double dx = (x + 0.5 - centerX) / radiusX;
            const double dy = (y + 0.5 - centerY) / radiusY;
            if (dx * dx + dy * dy <= 1.0) {
                Paint(x, y, color);
            }
        }
    }
}

void Canvas::DashedFrame(const Rect& rect, Rgba color) noexcept
{
    for (int x = rect.x; x < rect.Right(); ++x) {
        if ((x + rect.y) % 2 == 0) {
            Paint(x, rect.y, color);
        }
        if ((x + rect.Bottom() - 1) % 2 == 0) {
            Paint(x, rect.Bottom() - 1, color);
        }
    }
    for (int y = rect.y + 1; y < rect.Bottom() - 1; ++y) {
        if ((rect.x + y) % 2 == 0) {
            Paint(rect.x, y, color);
        }
        if ((rect.Right() - 1 + y) % 2 == 0) {
            Paint(rect.Right() - 1, y, color);
        }
    }
}

}
