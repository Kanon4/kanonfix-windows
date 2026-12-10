#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace kf::ui {

struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 0;
};

[[nodiscard]] constexpr Rgba Hex(std::uint32_t rgb, std::uint8_t alpha = 255) noexcept
{
    return {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8), static_cast<std::uint8_t>(rgb), alpha};
}

[[nodiscard]] constexpr std::uint8_t ToChannel(double value) noexcept
{
    return static_cast<std::uint8_t>(std::clamp(value, 0.0, 255.0) + 0.5);
}

[[nodiscard]] constexpr Rgba Mix(Rgba from, Rgba to, double amount) noexcept
{
    return {ToChannel(from.r + (to.r - from.r) * amount), ToChannel(from.g + (to.g - from.g) * amount),
            ToChannel(from.b + (to.b - from.b) * amount), from.a};
}

[[nodiscard]] constexpr Rgba Shade(Rgba color, double factor) noexcept
{
    return {ToChannel(color.r * factor), ToChannel(color.g * factor), ToChannel(color.b * factor), color.a};
}

[[nodiscard]] constexpr Rgba Translucent(Rgba color, double opacity) noexcept
{
    return {color.r, color.g, color.b, ToChannel(255.0 * opacity)};
}

namespace palette {

inline constexpr Rgba kWhite = Hex(0xffffff);
inline constexpr Rgba kBlack = Hex(0x000000);

inline constexpr Rgba kBody = Hex(0xcfcbc2);
inline constexpr Rgba kBodyHighlight = Hex(0xe8e5de);
inline constexpr Rgba kBodyShadow = Hex(0x99958c);
inline constexpr Rgba kFace = Hex(0x4b4b58);
inline constexpr Rgba kFaceStripe = Hex(0x383843);
inline constexpr Rgba kBezel = Hex(0x2a2a2a);
inline constexpr Rgba kBezelShine = Hex(0x555555);

inline constexpr Rgba kButton = Hex(0xa3215a);
inline constexpr Rgba kButtonShadow = Hex(0x6e1239);
inline constexpr Rgba kPad = Hex(0x2c2c33);
inline constexpr Rgba kPadShadow = Hex(0x111111);
inline constexpr Rgba kShoulder = Hex(0x8f8b82);
inline constexpr Rgba kShoulderShadow = Hex(0x6b685f);
inline constexpr Rgba kDropShadow = Hex(0x000000, 77);
inline constexpr Rgba kEngraving = Hex(0x000000, 90);

inline constexpr Rgba kInk = Hex(0x1d1d24);
inline constexpr Rgba kPaper = Hex(0xfff8dc);
inline constexpr Rgba kOutline = Hex(0x1a1a1a);

inline constexpr Rgba kLedOnline = Hex(0x3fdc5a);
inline constexpr Rgba kLedOffline = Hex(0xe53935);
inline constexpr Rgba kLocked = Hex(0xc62828);
inline constexpr Rgba kNetworkBadge = Hex(0x7fe0ff);
inline constexpr Rgba kRestartBadge = Hex(0xffd21f);

inline constexpr Rgba kStatusOk = Hex(0x9ff0a0);
inline constexpr Rgba kStatusWarning = Hex(0xffd21f);
inline constexpr Rgba kStatusFailed = Hex(0xff6b6b);
inline constexpr Rgba kStatusSkipped = Hex(0xa8a8b8);

inline constexpr Rgba kTagOnline = Hex(0xbdf5c8);
inline constexpr Rgba kTagOffline = Hex(0xffc9c9);
inline constexpr Rgba kTagRestart = Hex(0xffe9a6);

inline constexpr std::array<Rgba, 4> kLcd = {Hex(0x1d2b1d), Hex(0x46613a), Hex(0x8fa66b), Hex(0xc4cfa1)};

}

}
