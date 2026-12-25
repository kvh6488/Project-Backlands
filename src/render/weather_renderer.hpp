#pragma once

#include "core/viewport.hpp"
#include "world/weather.hpp"
#include <raylib.h>

// ============================================================================
// WeatherRenderer — extreme weather over the surface
// ============================================================================
// A tint over the whole view, and particles in front of it: rain and the odd
// flash for a storm, driven snow for a blizzard, slow bands of glare for a
// heatwave. A basic version, to test the rules that hang off the weather.
//
// PARTICLES HAVE NO STATE. Particle i starts at a hashed spot and moves at a
// hashed speed, so its place is a formula of the time, wrapped round the view
// - nothing to update, and a replay draws the same drops. The camera is taken
// off before wrapping, so they hang in the world and do not slide along with
// the player.
//
// Drawn after the canvas is blitted, not into it: blending into the canvas
// would thin the canvas's own alpha (see MazeState::render).
// ============================================================================
namespace weather {

// `target` is the camera's, in world pixels; `blitScale` canvas to window.
void draw(const Now &now, const Viewport &canvas, Vector2 target,
          float blitScale, float time);

} // namespace weather
