#include "ui/Sprites.h"

namespace kf::ui::sprites {

namespace {

using IconRows = std::array<std::string_view, 8>;

constexpr IconRows kShield = {".aaaaaa.", "abbbbbba", "abbccbba", "abccccba", "abbccbba", ".abbbba.", "..abba..", "...aa..."};
constexpr IconRows kFile = {"aaaaa...", "abbbaa..", "abbbbba.", "accccba.", "abbbbba.", "acccbba.", "abbbbba.", "aaaaaaa."};
constexpr IconRows kGrass = {"aaaaaaaa", "aaaaaaaa", "abaabaab", "bbbbbbbb", "bcbbbcbb", "bbbbbbbb", "bbcbbbcb", "bbbbbbbb"};
constexpr IconRows kTrash = {".aaaaaa.", "aaaaaaaa", ".abbbba.", ".abcbca.", ".abcbca.", ".abcbca.", ".abbbba.", "..aaaa.."};
constexpr IconRows kHeart = {".aa..aa.", "abbaabba", "abccbbba", "abcbbbba", ".abbbba.", "..abba..", "...aa...", "........"};
constexpr IconRows kGlobe = {"..aaaa..", ".abcbba.", "abcccbba", "abbcbbba", "abbbccba", "abbbbcba", ".abbbba.", "..aaaa.."};
constexpr IconRows kScroll = {".aaaaaa.", "abbbbbba", ".accccb.", ".abbbbb.", ".acccb..", ".abbbbb.", "abbbbbba", ".aaaaaa."};
constexpr IconRows kChip = {".a.a.a..", "bbbbbbb.", "bcccccb.", "bcbbbcb.", "bcbbbcb.", "bcccccb.", "bbbbbbb.", ".a.a.a.."};
constexpr IconRows kSkull = {".aaaaaa.", "abbbbbba", "bccbbccb", "bccbbccb", "abbbbbba", ".abbbba.", ".ababab.", "..aaaa.."};
constexpr IconRows kChest = {"aaaaaaaa", "abbbbbba", "abbbbbba", "aaaccaaa", "abbccbba", "abbbbbba", "abbbbbba", "aaaaaaaa"};
constexpr IconRows kClock = {"..aaaa..", ".abbbba.", "abbcbbba", "abbcbbba", "abbccbba", "abbbbbba", ".abbbba.", "..aaaa.."};
constexpr IconRows kGear = {"...aa...", ".aabbaa.", ".abbbba.", "abbccbba", "abbccbba", ".abbbba.", ".aabbaa.", "...aa..."};

}

std::span<const std::string_view> Icon(TaskIcon icon) noexcept
{
    switch (icon) {
    case TaskIcon::Shield:
        return kShield;
    case TaskIcon::File:
        return kFile;
    case TaskIcon::Grass:
        return kGrass;
    case TaskIcon::Trash:
        return kTrash;
    case TaskIcon::Heart:
        return kHeart;
    case TaskIcon::Globe:
        return kGlobe;
    case TaskIcon::Scroll:
        return kScroll;
    case TaskIcon::Chip:
        return kChip;
    case TaskIcon::Skull:
        return kSkull;
    case TaskIcon::Chest:
        return kChest;
    case TaskIcon::Clock:
        return kClock;
    case TaskIcon::Gear:
        return kGear;
    }
    return kGear;
}

Tint IconTint(TaskTint tint) noexcept
{
    switch (tint) {
    case TaskTint::Blue:
        return {Hex(0x0b1e4a), Hex(0x5aa0ff), Hex(0xffffff)};
    case TaskTint::Paper:
        return {Hex(0x1a1a1a), Hex(0xf2f2f2), Hex(0x7a7a7a)};
    case TaskTint::Grass:
        return {Hex(0x4caf2a), Hex(0x8a5a2b), Hex(0x5e3b17)};
    case TaskTint::Red:
        return {Hex(0x3a0a0a), Hex(0xe8312a), Hex(0xff9a94)};
    case TaskTint::Wood:
        return {Hex(0x3b2410), Hex(0xb07a3a), Hex(0xffd21f)};
    case TaskTint::Chip:
        return {Hex(0xc9a227), Hex(0x1f5f2a), Hex(0x3f9f4a)};
    case TaskTint::Bone:
        return {Hex(0x222222), Hex(0xeeeeee), Hex(0x111111)};
    case TaskTint::Gray:
        return {Hex(0x2b2b2b), Hex(0xb0b0b0), Hex(0x6a6a6a)};
    case TaskTint::Sky:
        return {Hex(0x0b2a4a), Hex(0x2f8fd8), Hex(0x3fbf5a)};
    case TaskTint::Gold:
        return {Hex(0x4a3000), Hex(0xffd21f), Hex(0xfff3a0)};
    }
    return {palette::kBlack, palette::kWhite, palette::kBlack};
}

void Draw(Canvas& canvas, std::span<const std::string_view> rows, const Tint& tint, Point origin)
{
    for (int y = 0; y < static_cast<int>(rows.size()); ++y) {
        for (int x = 0; x < static_cast<int>(rows[y].size()); ++x) {
            switch (rows[y][x]) {
            case 'a':
                canvas.Paint(origin.x + x, origin.y + y, tint.a);
                break;
            case 'b':
                canvas.Paint(origin.x + x, origin.y + y, tint.b);
                break;
            case 'c':
                canvas.Paint(origin.x + x, origin.y + y, tint.c);
                break;
            default:
                break;
            }
        }
    }
}

void Draw(Canvas& canvas, std::span<const std::string_view> rows, Rgba color, Point origin)
{
    Draw(canvas, rows, Tint{color, color, color}, origin);
}

}
