#pragma once

#include <raylib.h>

// ============================================================================
// entsprite — where everything is on assets/entrances.png
// ============================================================================
// The same rectangles as FRAMES in tools/build_entrances_sheet.py, which
// draws the sheet. Art pixels.
// ============================================================================
namespace entsprite {

inline constexpr Rectangle kHatchShut = {0, 16, 32, 32};
inline constexpr Rectangle kHatchOpen = {32, 16, 32, 32};
inline constexpr Rectangle kSinkholeShut = {64, 16, 48, 48};
inline constexpr Rectangle kSinkholeOpen = {112, 16, 48, 48};
inline constexpr Rectangle kVentShut = {0, 48, 16, 32};
inline constexpr Rectangle kVentOpen = {16, 48, 16, 32};
inline constexpr Rectangle kLadder = {0, 80, 16, 36};
// Rows of the ladder below the foot of the wall it leans on.
inline constexpr float kLadderFeet = 4;
inline constexpr Rectangle kDuct = {16, 80, 16, 48};
inline constexpr Rectangle kLiftMound = {32, 80, 80, 80};
inline constexpr Rectangle kLiftPortal = {208, 16, 48, 64};
inline constexpr Rectangle kLiftDoorL = {256, 16, 16, 32};
inline constexpr Rectangle kLiftDoorR = {272, 16, 16, 32};
// The doorway in each lift, from its frame's top-left corner.
inline constexpr Rectangle kMoundDoorway = {24, 48, 32, 32};
inline constexpr Rectangle kPortalDoorway = {8, 32, 32, 32};

} // namespace entsprite
