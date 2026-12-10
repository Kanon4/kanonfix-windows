#pragma once

#include "core/Task.h"
#include "ui/Canvas.h"

#include <array>
#include <span>
#include <string_view>

namespace kf::ui::sprites {

struct Tint {
    Rgba a;
    Rgba b;
    Rgba c;
};

inline constexpr std::array<std::string_view, 5> kCheck = {"....a", "...a.", "a.a..", ".a...", "....."};
inline constexpr std::array<std::string_view, 5> kCross = {"a...a", ".a.a.", "..a..", ".a.a.", "a...a"};
inline constexpr std::array<std::string_view, 5> kNetwork = {".aaa.", "a.a.a", "aaaaa", "a.a.a", ".aaa."};
inline constexpr std::array<std::string_view, 5> kRestart = {"..a..", "a.a.a", "a.a.a", "a...a", ".aaa."};

[[nodiscard]] std::span<const std::string_view> Icon(TaskIcon icon) noexcept;
[[nodiscard]] Tint IconTint(TaskTint tint) noexcept;

void Draw(Canvas& canvas, std::span<const std::string_view> rows, const Tint& tint, Point origin);
void Draw(Canvas& canvas, std::span<const std::string_view> rows, Rgba color, Point origin);

}
