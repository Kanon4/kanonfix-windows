#pragma once

#include "ui/Geometry.h"

namespace kf::ui::layout {

inline constexpr int kCanvasWidth = 336;
inline constexpr int kCanvasHeight = 156;

inline constexpr Rect kBody{8, 8, 320, 125};
inline constexpr int kBodyRadius = 52;
inline constexpr Rect kFace{51, 21, 234, 98};
inline constexpr int kFaceRadius = 8;
inline constexpr Rect kBezel{56, 24, 120, 92};
inline constexpr int kBezelRadius = 3;
inline constexpr Rect kLcd{60, 28, 112, 84};

inline constexpr Rect kShoulderLeft{44, 0, 37, 12};
inline constexpr Rect kShoulderRight{255, 0, 37, 12};
inline constexpr Rect kPower{270, 13, 7, 7};

inline constexpr Rect kPadVertical{26, 56, 10, 29};
inline constexpr Rect kPadHorizontal{17, 65, 29, 10};
inline constexpr Rect kPadUp{24, 52, 14, 14};
inline constexpr Rect kPadDown{24, 75, 14, 14};
inline constexpr Rect kPadLeft{13, 63, 14, 14};
inline constexpr Rect kPadRight{35, 63, 14, 14};
inline constexpr Point kBrandLabel{24, 100};

inline constexpr Rect kLed{294, 44, 5, 5};
inline constexpr Point kNetworkLabel{301, 43};
inline constexpr Rect kButtonA{308, 53, 13, 13};
inline constexpr Rect kButtonB{294, 65, 13, 13};
inline constexpr Point kLabelA{301, 55};
inline constexpr Point kLabelB{287, 69};
inline constexpr Rect kStart{288, 81, 33, 13};

inline constexpr Rect kList{181, 24, 100, 92};
inline constexpr int kHeaderTop = 26;
inline constexpr int kFirstRowTop = 37;
inline constexpr int kRowHeight = 11;
inline constexpr Rect kPreviousPage{181, 24, 12, 11};
inline constexpr Rect kNextPage{269, 24, 12, 11};
inline constexpr int kRowCheckbox = 2;
inline constexpr int kRowIcon = 11;
inline constexpr int kRowLabel = 21;
inline constexpr int kRowBadges = 71;
inline constexpr int kRowHelp = 90;

inline constexpr Rect kPopup{82, 17, 172, 104};
inline constexpr int kVersionLabelTop = 123;

}
