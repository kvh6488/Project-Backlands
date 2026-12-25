#include "render/weather_renderer.hpp"
#include "core/grid.hpp"
#include "render/theme.hpp"
#include "world/noise.hpp"
#include <cmath>

namespace weather {
namespace {

constexpr uint32_t kSalt = 0x3ea7e12u;
constexpr float kArt = grid::WORLD_SCALE; // canvas px per art px

float wrap(float v, float size) { return v - size * std::floor(v / size); }
float snap(float v) { return std::floor(v / kArt) * kArt; }

// Particle i of `count`, falling at (vx, vy) canvas px a second, give or take
// a third. `part` draws it from its top-left corner.
template <typename Part>
void fall(int count, float vx, float vy, const Viewport &canvas, Vector2 target,
          float time, Part part) {
  constexpr float kMargin = 32.0f; // enters and leaves out of sight
  const float w = canvas.width + 2 * kMargin, h = canvas.height + 2 * kMargin;
  for (int i = 0; i < count; ++i) {
    const float speed = 0.67f + 0.66f * noise::unit(i, 2, kSalt);
    const float x = noise::unit(i, 0, kSalt) * w + vx * speed * time - target.x;
    const float y = noise::unit(i, 1, kSalt) * h + vy * speed * time - target.y;
    part(i, snap(wrap(x, w) - kMargin), snap(wrap(y, h) - kMargin));
  }
}

void veil(const Viewport &canvas, Color c, float alpha) {
  DrawRectangle(0, 0, canvas.width, canvas.height, Fade(c, alpha));
}

void storm(const Viewport &canvas, Vector2 target, float s, float time) {
  veil(canvas, theme::stormGloom, 0.42f * s);
  fall((int)(420 * s), -190.0f, 760.0f, canvas, target, time, [&](int i, float x, float y) {
    // A drop is a slanted streak, three steps down and to the left.
    const float len = (i % 3 + 2) * kArt;
    for (int k = 0; k < 3; ++k)
      DrawRectangleRec({x - k * kArt, y + k * len, kArt, len}, Fade(theme::rain, 0.5f));
  });
  // One soft flash about every 12 seconds.
  constexpr float kSlot = 4.0f;
  const int slot = (int)(time / kSlot);
  const float into = time - slot * kSlot;
  if (noise::unit(slot, 7, kSalt) < 0.33f && into < 0.5f)
    veil(canvas, theme::lightning, 0.30f * s * (1.0f - into / 0.5f));
}

void blizzard(const Viewport &canvas, Vector2 target, float s, float time) {
  const float gust = 0.5f + 0.5f * std::sin(time * 0.7f);
  veil(canvas, theme::blizzardVeil, (0.34f + 0.14f * gust) * s);
  fall((int)(620 * s), -520.0f, 230.0f, canvas, target, time, [&](int i, float x, float y) {
    const float size = (i % 4 == 0 ? 2 : 1) * kArt;
    DrawRectangleRec({x, y, i % 3 == 0 ? 3 * size : size, size}, Fade(theme::flake, 0.9f));
  });
}

void heatwave(const Viewport &canvas, float s, float time) {
  veil(canvas, theme::heat, 0.20f * s);
  // Bands of glare climbing the screen.
  constexpr float kBand = 96.0f;
  const float up = wrap(time * 14.0f, 2 * kBand);
  for (float y = -up; y < canvas.height; y += 2 * kBand)
    for (int k = 0; k < (int)(kBand / kArt); ++k) {
      const float t = (k + 0.5f) * kArt / kBand;
      DrawRectangleRec({0, snap(y) + k * kArt, (float)canvas.width, kArt},
                       Fade(theme::lightning, 0.10f * s * std::sin(t * PI)));
    }
}

} // namespace

void draw(const Now &now, const Viewport &canvas, Vector2 target,
          float blitScale, float time) {
  if (!now.active())
    return;
  Camera2D window{};
  window.zoom = blitScale;
  BeginMode2D(window);
  switch (now.type) {
  case Type::STORM: storm(canvas, target, now.strength, time); break;
  case Type::BLIZZARD: blizzard(canvas, target, now.strength, time); break;
  case Type::HEATWAVE: heatwave(canvas, now.strength, time); break;
  case Type::NONE: break;
  }
  EndMode2D();
}

} // namespace weather
