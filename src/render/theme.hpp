#pragma once
// ==== theme ====
// Presentation colour roles, each a step of the master palette (core/palette.hpp).
// UI code names a role - never a ramp step, never a raylib named colour - so
// a palette change is one edit to assets/palette.json plus a header regen,
// and a role change is one line here. Lives in render/ because both the UI
// and the renderers draw from it, and ui/ may include render/, not the
// reverse. Alpha is applied at the draw site with Fade(); the roles are opaque.
//
// Only fills and text go through roles. A WHITE passed to DrawTexture is a
// tint multiplier, not a colour, and stays WHITE.

#include "core/palette.hpp"

namespace theme {

inline constexpr Color ground = pal::neutral[0];     // panels, dimming overlays
inline constexpr Color groundCool = pal::grey[0];    // map void, off-map
inline constexpr Color border = pal::neutral[3];     // slot outlines
inline constexpr Color inkDim = pal::neutral[5];     // secondary text
inline constexpr Color ink = pal::neutral[7];        // primary text
inline constexpr Color highlight = pal::yellow[12];  // selected slot, tooltip title
inline constexpr Color good = pal::accent[5];        // enough ingredients, craftable, popups
inline constexpr Color bad = pal::accent[3];         // missing ingredients, uncraftable
inline constexpr Color health = pal::accent[2];      // the health bar
inline constexpr Color stamina = pal::yellow[9];     // the stamina bar
inline constexpr Color mapWall = pal::neutral[3];
inline constexpr Color mapZone = pal::accent[3];        // shifting-zone cells on the map
inline constexpr Color mapPlayer = pal::accent[4];      // lavender dot, ringed in ground
inline constexpr Color mapEntrance = pal::accent[5];    // a way up, on a drawn map
inline constexpr Color mapHole = pal::brown[8];         // where a sinkhole drops you
inline constexpr Color dust = pal::yellow[12];             // a slam, gathering and going
inline constexpr Color radiationGlow = pal::green[6];   // barrel halos, additive; true green (accent lime reads yellow)

// Overworld biome fills: the debug island map paints these (the surface
// itself draws its tile sheets).
inline constexpr Color ocean = pal::blue[0];
inline constexpr Color lake = pal::blue[4];
inline constexpr Color river = pal::blue[7];
inline constexpr Color swamp = pal::grey[4];
inline constexpr Color beach = pal::yellow[9];
inline constexpr Color grassland = pal::green[11];
inline constexpr Color forest = pal::green[6];
inline constexpr Color wetland = pal::green[3];
inline constexpr Color mountain = pal::grey[6];
inline constexpr Color snow = pal::grey[11];
inline constexpr Color ice = pal::blue[9];
inline constexpr Color coastal = pal::yellow[7];

// Extreme weather, drawn over the surface.
inline constexpr Color stormGloom = pal::grey[1];
inline constexpr Color rain = pal::grey[8];
inline constexpr Color lightning = pal::grey[11];
inline constexpr Color blizzardVeil = pal::grey[10];
inline constexpr Color flake = pal::grey[11];
inline constexpr Color flakeShade = pal::grey[8];
inline constexpr Color heat = pal::yellow[11];

}  // namespace theme
