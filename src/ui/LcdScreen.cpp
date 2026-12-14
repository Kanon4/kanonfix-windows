#include "ui/LcdScreen.h"

#include "ui/PixelFont.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <string_view>

namespace kf::ui {

namespace {

constexpr int kWidth = LcdScreen::kWidth;
constexpr int kHeight = LcdScreen::kHeight;

constexpr std::uint8_t kInk = 0;
constexpr std::uint8_t kShadow = 1;
constexpr std::uint8_t kLight = 2;
constexpr std::uint8_t kBackground = 3;

constexpr double kIdleSpeed = 1.2;
constexpr double kBusySpeed = 4.2;
constexpr double kTilt = 0.6;
constexpr double kCenterX = 56.0;
constexpr double kCenterY = 34.0;
constexpr double kFocal = 50.0;
constexpr double kDistance = 4.2;
constexpr double kLitFaceRatio = 0.55;

constexpr int kTextRow = 56;
constexpr int kDetailRow = 65;
constexpr int kBarTop = 74;
constexpr int kBarHeight = 8;
constexpr int kMessageRow = 64;
constexpr int kMessageRowWithSub = 60;
constexpr int kSubMessageRow = 70;
constexpr size_t kColumns = 18;
constexpr size_t kTitleColumns = 12;

struct Vec2 {
    double x;
    double y;
};

struct Vec3 {
    double x;
    double y;
    double z;
};

constexpr std::array<Vec3, 8> kVertices = {{{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
                                            {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}}};
constexpr std::array<std::array<int, 4>, 6> kFaces = {{{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7},
                                                       {1, 5, 6, 2}, {4, 5, 1, 0}, {3, 2, 6, 7}}};

std::string_view Fit(std::string_view text, size_t columns)
{
    return text.substr(0, std::min(text.size(), columns));
}

class Levels {
public:
    Levels() { cells_.fill(kBackground); }

    [[nodiscard]] std::uint8_t Get(int x, int y) const noexcept { return cells_[static_cast<size_t>(y) * kWidth + x]; }

    void Set(int x, int y, std::uint8_t level) noexcept
    {
        if (x >= 0 && y >= 0 && x < kWidth && y < kHeight) {
            cells_[static_cast<size_t>(y) * kWidth + x] = level;
        }
    }

    void Fill(int x, int y, int width, int height, std::uint8_t level) noexcept
    {
        for (int row = y; row < y + height; ++row) {
            for (int column = x; column < x + width; ++column) {
                Set(column, row, level);
            }
        }
    }

    void Frame(int x, int y, int width, int height, std::uint8_t level) noexcept
    {
        Fill(x, y, width, 1, level);
        Fill(x, y + height - 1, width, 1, level);
        Fill(x, y, 1, height, level);
        Fill(x + width - 1, y, 1, height, level);
    }

    void Line(Vec2 from, Vec2 to, std::uint8_t level) noexcept
    {
        int x0 = static_cast<int>(std::lround(from.x));
        int y0 = static_cast<int>(std::lround(from.y));
        const int x1 = static_cast<int>(std::lround(to.x));
        const int y1 = static_cast<int>(std::lround(to.y));
        const int dx = std::abs(x1 - x0);
        const int dy = -std::abs(y1 - y0);
        const int stepX = x0 < x1 ? 1 : -1;
        const int stepY = y0 < y1 ? 1 : -1;
        int error = dx + dy;
        while (true) {
            Set(x0, y0, level);
            if (x0 == x1 && y0 == y1) {
                break;
            }
            const int doubled = 2 * error;
            if (doubled >= dy) {
                error += dy;
                x0 += stepX;
            }
            if (doubled <= dx) {
                error += dx;
                y0 += stepY;
            }
        }
    }

    void Polygon(std::span<const Vec2> points, std::uint8_t level) noexcept
    {
        double top = points.front().y;
        double bottom = points.front().y;
        for (const Vec2& point : points) {
            top = std::min(top, point.y);
            bottom = std::max(bottom, point.y);
        }

        const int firstRow = std::max(0, static_cast<int>(std::floor(top)));
        const int lastRow = std::min(kHeight - 1, static_cast<int>(std::ceil(bottom)));
        for (int y = firstRow; y <= lastRow; ++y) {
            const double sample = y + 0.5;
            std::array<double, 8> crossings{};
            size_t count = 0;
            for (size_t index = 0; index < points.size() && count < crossings.size(); ++index) {
                const Vec2 a = points[index];
                const Vec2 b = points[(index + 1) % points.size()];
                if ((a.y <= sample && b.y > sample) || (b.y <= sample && a.y > sample)) {
                    crossings[count++] = a.x + (sample - a.y) * (b.x - a.x) / (b.y - a.y);
                }
            }
            std::sort(crossings.begin(), crossings.begin() + count);
            for (size_t index = 0; index + 1 < count; index += 2) {
                const int start = static_cast<int>(std::ceil(crossings[index] - 0.5));
                const int end = static_cast<int>(std::floor(crossings[index + 1] - 0.5));
                for (int x = start; x <= end; ++x) {
                    Set(x, y, level);
                }
            }
        }
    }

    void Text(std::string_view text, int x, int y) noexcept
    {
        font::ForEachPixel(text, x, y, [this](int px, int py) { Set(px, py, kInk); });
    }

    void CenteredText(std::string_view text, int y) noexcept { Text(text, (kWidth - font::TextWidth(text)) / 2, y); }

private:
    std::array<std::uint8_t, static_cast<size_t>(kWidth) * kHeight> cells_{};
};

Vec2 Midpoint(Vec2 a, Vec2 b) noexcept
{
    return {(a.x + b.x) / 2.0, (a.y + b.y) / 2.0};
}

void DrawCube(Levels& lcd, double angle)
{
    const double cosYaw = std::cos(angle);
    const double sinYaw = std::sin(angle);
    const double cosPitch = std::cos(angle * kTilt);
    const double sinPitch = std::sin(angle * kTilt);

    std::array<Vec3, kVertices.size()> projected{};
    for (size_t index = 0; index < kVertices.size(); ++index) {
        const Vec3 vertex = kVertices[index];
        const double x = vertex.x * cosYaw - vertex.z * sinYaw;
        const double turnedZ = vertex.x * sinYaw + vertex.z * cosYaw;
        const double y = vertex.y * cosPitch - turnedZ * sinPitch;
        const double z = vertex.y * sinPitch + turnedZ * cosPitch;
        const double scale = kFocal / (z + kDistance);
        projected[index] = {kCenterX + x * scale, kCenterY + y * scale, z};
    }

    std::array<size_t, kFaces.size()> order{};
    for (size_t index = 0; index < order.size(); ++index) {
        order[index] = index;
    }
    const auto depth = [&](size_t face) {
        double sum = 0.0;
        for (const int vertex : kFaces[face]) {
            sum += projected[vertex].z;
        }
        return sum;
    };
    std::ranges::sort(order, [&](size_t left, size_t right) { return depth(left) > depth(right); });

    const double faceOnArea = std::pow(2.0 * kFocal / kDistance, 2.0);
    for (const size_t face : order) {
        std::array<Vec2, 4> corners{};
        for (size_t corner = 0; corner < corners.size(); ++corner) {
            const Vec3& point = projected[kFaces[face][corner]];
            corners[corner] = {point.x, point.y};
        }
        const Vec2 a = corners[0];
        const Vec2 b = corners[1];
        const Vec2 c = corners[2];
        const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area <= 0.0) {
            continue;
        }

        lcd.Polygon(corners, area / faceOnArea > kLitFaceRatio ? kLight : kShadow);
        for (size_t corner = 0; corner < corners.size(); ++corner) {
            lcd.Line(corners[corner], corners[(corner + 1) % corners.size()], kInk);
        }
        lcd.Line(Midpoint(corners[0], corners[1]), Midpoint(corners[2], corners[3]), kInk);
        lcd.Line(Midpoint(corners[1], corners[2]), Midpoint(corners[3], corners[0]), kInk);
    }
}

}

void LcdScreen::Advance(double seconds, bool busy) noexcept
{
    constexpr double fullCycle = 10.0 * std::numbers::pi;
    angle_ = std::fmod(angle_ + seconds * (busy ? kBusySpeed : kIdleSpeed), fullCycle);
}

void LcdScreen::Render(Canvas& canvas, Point origin, const LcdContent& content, double now) const
{
    Levels lcd;
    DrawCube(lcd, angle_);

    lcd.Text(Fit(content.corner, 8), 2, 2);
    const std::string_view network = content.online ? "NET" : "OFF";
    const int networkX = kWidth - 2 - font::TextWidth(network);
    lcd.Text(network, networkX, 2);
    if (!content.online) {
        lcd.Fill(networkX - 1, 5, font::TextWidth(network) + 2, 1, kInk);
    }

    if (content.progress) {
        lcd.Text(Fit(content.title, kTitleColumns), 2, kTextRow);
        lcd.Text(content.value, kWidth - 2 - font::TextWidth(content.value), kTextRow);
        lcd.Text(Fit(content.detail, kColumns), 2, kDetailRow);
        lcd.Frame(2, kBarTop, kWidth - 4, kBarHeight, kInk);
        if (*content.progress < 0) {
            const auto x = static_cast<int>((kWidth - 26) * (0.5 - 0.5 * std::cos(now * 3)));
            lcd.Fill(4 + x, kBarTop + 2, 18, kBarHeight - 4, kInk);
        } else {
            lcd.Fill(4, kBarTop + 2, (kWidth - 8) * std::clamp(*content.progress, 0, 100) / 100, kBarHeight - 4, kInk);
        }
    } else {
        const bool visible = !content.blink || std::fmod(now, 1.0) < 0.66;
        if (visible) {
            lcd.CenteredText(Fit(content.message, kColumns), content.subMessage.empty() ? kMessageRow : kMessageRowWithSub);
        }
        if (!content.subMessage.empty()) {
            lcd.CenteredText(Fit(content.subMessage, kColumns), kSubMessageRow);
        }
    }

    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            canvas.Set(origin.x + x, origin.y + y, palette::kLcd[lcd.Get(x, y)]);
        }
    }
}

}
