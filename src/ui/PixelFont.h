#pragma once

#include "ui/Canvas.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace kf::ui::font {

inline constexpr int kGlyphWidth = 5;
inline constexpr int kGlyphHeight = 7;
inline constexpr int kAdvance = 6;
inline constexpr int kLineHeight = 9;

using GlyphRows = std::array<std::uint8_t, kGlyphHeight>;

[[nodiscard]] const GlyphRows& Glyph(char character) noexcept;

[[nodiscard]] constexpr int TextWidth(std::string_view text) noexcept
{
    return text.empty() ? 0 : static_cast<int>(text.size()) * kAdvance - 1;
}

template <typename Plot>
void ForEachPixel(std::string_view text, int x, int y, Plot&& plot)
{
    for (const char character : text) {
        const GlyphRows& rows = Glyph(character);
        for (int row = 0; row < kGlyphHeight; ++row) {
            for (int column = 0; column < kGlyphWidth; ++column) {
                if (rows[row] & (0x10 >> column)) {
                    plot(x + column, y + row);
                }
            }
        }
        x += kAdvance;
    }
}

void Print(Canvas& canvas, std::string_view text, int x, int y, Rgba color);

inline constexpr int kTinyHeight = 5;

[[nodiscard]] int TinyTextWidth(std::string_view text) noexcept;
void PrintTiny(Canvas& canvas, std::string_view text, int x, int y, Rgba color);

}
