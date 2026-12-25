#pragma once

#include "core/viewport.hpp"
#include "world/overworld.hpp"
#include "world/weather.hpp"
#include <raylib.h>
#include <vector>

// ============================================================================
// WeatherRenderer — extreme weather over the surface
// ============================================================================
// A tint over the view, and particles in front of it: rain and the odd flash
// for a storm, driven snow for a blizzard, slow bands of glare for a heatwave.
// A basic version, to test the rules that hang off the weather.
//
// WHERE. A blizzard blows only over ground under snow and a heatwave only over
// ground that is not; a storm is everywhere. Each frame every tile in view
// gets a COVER, 0-1: the share of the tiles round it (a box blur) that are on
// the weather's side, stretched so that it reaches 0 at the snow's own edge and
// 1 a few tiles in. The tint is that grid drawn as one small texture stretched
// over the view, read bilinear, so it thins out smoothly; a particle fades by
// the cover where it is.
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
class WeatherRenderer {
public:
  WeatherRenderer() = default;
  ~WeatherRenderer();
  WeatherRenderer(const WeatherRenderer &) = delete;
  WeatherRenderer &operator=(const WeatherRenderer &) = delete;

  // `camera` is the canvas's; `blitScale` canvas to window.
  void draw(const Overworld &world, const Calendar &cal, const Camera2D &camera,
            const Viewport &canvas, float blitScale, float time);

  // How far (tiles) from the snow's edge the weather reaches full strength.
  static constexpr int kEdge = 5;

private:
  void buildCover(const Overworld &world, const Calendar &cal, weather::Type type,
                  const Camera2D &camera, const Viewport &canvas);
  float coverAt(float x, float y) const; // canvas px
  // Tints the canvas rows [y, y + h) by the cover.
  void veil(Color c, float alpha, float y, float h) const;
  void veil(Color c, float alpha) const { veil(c, alpha, 0, (float)m_canvas.height); }
  template <typename Part>
  void fall(int count, float vx, float vy, float time, Part part) const;

  void storm(float strength, float time) const;
  void blizzard(float strength, float time) const;
  void heatwave(float strength, float time) const;

  Viewport m_canvas;
  Vector2 m_target{};
  // The cover, one value per tile, and where its first tile is on the canvas.
  std::vector<float> m_cover;
  std::vector<Color> m_pixels;
  Texture2D m_texture{};
  int m_w = 0, m_h = 0;
  float m_x0 = 0, m_y0 = 0;
};
