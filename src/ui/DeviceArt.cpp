#include "ui/DeviceArt.h"

#include "app/Version.h"
#include "ui/Layout.h"
#include "ui/PixelFont.h"

#include <cmath>
#include <optional>

namespace kf::ui::art {

namespace {

constexpr int kBlock = 2;
constexpr int kSideDepth = 7;
constexpr int kNearShadowShift = 12;
constexpr int kNearShadowGrow = 3;
constexpr int kFarShadowShift = 14;
constexpr int kFarShadowGrow = 7;
constexpr Rgba kNearShadow = Hex(0x000000, 97);
constexpr Rgba kFarShadow = Hex(0x000000, 56);
constexpr Rgba kEngravingDeep = Hex(0x000000, 105);
constexpr Rgba kEngravingLight = Hex(0xffffff, 120);

bool InsideBody(double x, double y, int grow = 0)
{
    return InsideRoundRect(layout::kBody.Inflate(grow), layout::kBodyRadius + grow, x, y);
}

double Noise(int x, int y)
{
    const double value = std::sin(x * 12.9898 + y * 78.233) * 43758.5453;
    return value - std::floor(value);
}

std::optional<Rgba> SideColor(double x, double y, int blockX, int blockY)
{
    for (int depth = 1; depth <= kSideDepth; ++depth) {
        if (InsideBody(x, y - depth * kBlock)) {
            const Rgba base = depth == 1 ? palette::kBody : palette::kBodyShadow;
            return Shade(base, (1.0 - depth * 0.05) * (0.8 + Noise(blockX, blockY) * 0.2));
        }
    }
    return std::nullopt;
}

void DrawUnderside(Canvas& canvas)
{
    for (int blockY = 0; blockY * kBlock < canvas.Height(); ++blockY) {
        for (int blockX = 0; blockX * kBlock < canvas.Width(); ++blockX) {
            const double x = blockX * kBlock + kBlock / 2.0;
            const double y = blockY * kBlock + kBlock / 2.0;
            if (InsideBody(x, y)) {
                continue;
            }
            const Rect block{blockX * kBlock, blockY * kBlock, kBlock, kBlock};
            if (const auto side = SideColor(x, y, blockX, blockY)) {
                canvas.FillRect(block, *side);
            } else if (InsideBody(x, y - kNearShadowShift, kNearShadowGrow)) {
                if ((blockX + blockY) % 2 == 0) {
                    canvas.FillRect(block, kNearShadow);
                }
            } else if (InsideBody(x, y - kFarShadowShift, kFarShadowGrow)) {
                if (blockX % 2 == 0 && blockY % 2 == 0) {
                    canvas.FillRect(block, kFarShadow);
                }
            }
        }
    }
}

void DrawShoulder(Canvas& canvas, const Rect& rect, std::string_view label)
{
    canvas.FillRoundRect(rect, 3, palette::kShoulderShadow);
    canvas.FillRoundRect({rect.x, rect.y, rect.width, rect.height - 1}, 3, palette::kShoulder);
    font::Print(canvas, label, rect.x + (rect.width - font::TextWidth(label)) / 2, rect.y + 1, palette::kPad);
}

Rgba BodyGradient(double position)
{
    if (position < 0.2) {
        return Mix(palette::kBodyHighlight, palette::kBody, position / 0.2);
    }
    if (position < 0.78) {
        return palette::kBody;
    }
    return Mix(palette::kBody, palette::kBodyShadow, (position - 0.78) / 0.22);
}

void DrawBody(Canvas& canvas)
{
    const Rect body = layout::kBody;
    for (int y = body.y; y < body.Bottom(); ++y) {
        const Rgba row = BodyGradient((y - body.y + 0.5) / body.height);
        for (int x = body.x; x < body.Right(); ++x) {
            const double px = x + 0.5;
            const double py = y + 0.5;
            if (!InsideBody(px, py)) {
                continue;
            }
            Rgba color = row;
            if (!InsideBody(px, py - 2)) {
                color = Mix(color, palette::kWhite, 0.45);
            } else if (!InsideBody(px, py + 2)) {
                color = Mix(color, palette::kBlack, 0.18);
            }
            canvas.Set(x, y, color);
        }
    }
}

template <typename Paint>
void PaintRounded(Canvas& canvas, const Rect& rect, int radius, Paint&& paint)
{
    for (int y = rect.y; y < rect.Bottom(); ++y) {
        for (int x = rect.x; x < rect.Right(); ++x) {
            const double px = x + 0.5;
            const double py = y + 0.5;
            if (!InsideRoundRect(rect, radius, px, py)) {
                continue;
            }
            const bool edge = !InsideRoundRect(rect, radius, px - 1, py) || !InsideRoundRect(rect, radius, px + 1, py) ||
                              !InsideRoundRect(rect, radius, px, py - 1) || !InsideRoundRect(rect, radius, px, py + 1);
            canvas.Set(x, y, paint(x, y, edge));
        }
    }
}

void DrawFaceplate(Canvas& canvas)
{
    const Rect face = layout::kFace;
    PaintRounded(canvas, face, layout::kFaceRadius, [&](int, int y, bool edge) {
        const Rgba stripe = (y - face.y) % 4 == 3 ? palette::kFaceStripe : palette::kFace;
        return edge ? Mix(stripe, palette::kBlack, 0.25) : stripe;
    });
}

void DrawBezel(Canvas& canvas)
{
    const Rect bezel = layout::kBezel;
    PaintRounded(canvas, bezel, layout::kBezelRadius, [&](int, int y, bool edge) {
        if (edge) {
            return palette::kBlack;
        }
        return y == bezel.y + 1 ? palette::kBezelShine : palette::kBezel;
    });
}

void DrawEngravings(Canvas& canvas)
{
    font::Print(canvas, "KF", layout::kBrandLabel.x, layout::kBrandLabel.y, palette::kEngraving);
    font::Print(canvas, "NET", layout::kNetworkLabel.x, layout::kNetworkLabel.y, palette::kEngraving);
    font::Print(canvas, "A", layout::kLabelA.x, layout::kLabelA.y, palette::kEngraving);
    font::Print(canvas, "B", layout::kLabelB.x, layout::kLabelB.y, palette::kEngraving);

    constexpr std::string_view version = "V" KANONFIX_VERSION_TEXT;
    const int x = layout::kList.x + (layout::kList.width - font::TinyTextWidth(version)) / 2;
    font::PrintTiny(canvas, version, x, layout::kVersionLabelTop + 1, kEngravingLight);
    font::PrintTiny(canvas, version, x, layout::kVersionLabelTop, kEngravingDeep);
}

void DrawPad(Canvas& canvas, bool pressed)
{
    const int offset = pressed ? 1 : 0;
    const Rect vertical = layout::kPadVertical.Offset(0, offset);
    const Rect horizontal = layout::kPadHorizontal.Offset(0, offset);
    if (!pressed) {
        canvas.FillRect(layout::kPadVertical.Offset(0, 1), palette::kDropShadow);
        canvas.FillRect(layout::kPadHorizontal.Offset(0, 1), palette::kDropShadow);
    }
    canvas.FillRect(vertical, palette::kPadShadow);
    canvas.FillRect(horizontal, palette::kPadShadow);
    canvas.FillRect({vertical.x, vertical.y, vertical.width, vertical.height - 1}, palette::kPad);
    canvas.FillRect({horizontal.x, horizontal.y, horizontal.width, horizontal.height - 1}, palette::kPad);
}

void DrawRoundButton(Canvas& canvas, const Rect& bounds, bool pressed)
{
    const Rect button = bounds.Offset(0, pressed ? 1 : 0);
    if (!pressed) {
        canvas.FillEllipse(bounds.Offset(0, 1), palette::kDropShadow);
    }
    canvas.FillEllipse(button, palette::kButtonShadow);
    canvas.FillEllipse({button.x, button.y, button.width, button.height - 2}, palette::kButton);
}

void DrawStartButton(Canvas& canvas, bool pressed)
{
    const Rect button = layout::kStart.Offset(0, pressed ? 1 : 0);
    const int radius = button.height / 2;
    if (!pressed) {
        canvas.FillRoundRect(layout::kStart.Offset(0, 1), radius, palette::kDropShadow);
    }
    canvas.FillRoundRect(button, radius, palette::kButtonShadow);
    canvas.FillRoundRect({button.x, button.y, button.width, button.height - 2}, radius, palette::kButton);
    constexpr std::string_view label = "START";
    font::Print(canvas, label, button.x + (button.width - font::TextWidth(label)) / 2, button.y + 3, palette::kWhite);
}

void DrawLed(Canvas& canvas, bool online)
{
    canvas.FillRect(layout::kLed.Inflate(1), Hex(0x000000, 102));
    canvas.FillRect(layout::kLed, online ? palette::kLedOnline : palette::kLedOffline);
}

void DrawPowerButton(Canvas& canvas, bool pressed)
{
    const Rect button = layout::kPower.Offset(0, pressed ? 1 : 0);
    if (!pressed) {
        canvas.FillEllipse(layout::kPower.Offset(0, 1), palette::kDropShadow);
    }
    canvas.FillEllipse(button, palette::kPadShadow);
    canvas.FillEllipse(button.Inflate(-1), palette::kPad);
    canvas.Set(button.x + 2, button.y + 2, palette::kBezelShine);
}

bool IsPadControl(Control control)
{
    return control == Control::Up || control == Control::Down || control == Control::Left || control == Control::Right;
}

}

void DrawShell(Canvas& canvas)
{
    canvas.Clear();
    DrawUnderside(canvas);
    DrawShoulder(canvas, layout::kShoulderLeft, "L");
    DrawShoulder(canvas, layout::kShoulderRight, "R");
    DrawBody(canvas);
    DrawFaceplate(canvas);
    DrawBezel(canvas);
    DrawEngravings(canvas);
}

void DrawControls(Canvas& canvas, Control pressed, bool online)
{
    DrawPad(canvas, IsPadControl(pressed));
    DrawRoundButton(canvas, layout::kButtonA, pressed == Control::ButtonA);
    DrawRoundButton(canvas, layout::kButtonB, pressed == Control::ButtonB);
    DrawStartButton(canvas, pressed == Control::Start);
    DrawPowerButton(canvas, pressed == Control::Power);
    DrawLed(canvas, online);
}

}
