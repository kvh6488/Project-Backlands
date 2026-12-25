#pragma once

#include "entities/mobs.hpp"
#include <array>
#include <raylib.h>

// ============================================================================
// HitEffects — what a blow looks like: chips, a shake, a moment's stillness
// ============================================================================
// Presentation only; nothing here is read by the game except frozen(), which
// holds the whole fight still for a few ticks after a blow lands (hit-stop).
// That pause is most of what makes a hit feel heavy. One swing can meet
// several mobs on different ticks; only the first stops it for long, or it
// would stutter through a crowd.
//
// The shake is a decaying "trauma" squared, so small blows barely move the
// camera and a slam throws it. It moves by whole canvas pixels, or the pixel
// art would shimmer. Chips live in a fixed ring buffer: the newest overwrites
// the oldest and nothing is ever allocated. No random stream is used - a hash
// of a counter scatters them, so scripted runs stay identical.
// ============================================================================
class HitEffects {
public:
  void take(const Impact &hit);
  void update(float dt);

  // True on a tick the fight should stand still. Counts it off.
  bool frozen() { return m_freeze > 0 && m_freeze--; }
  Vector2 cameraOffset() const;
  // World space, over everything that stands.
  void draw() const;
  // Window space: the edges go red for a moment when he is hit.
  void drawHurt(float health) const;

private:
  struct Chip {
    Vector2 pos, vel;
    float life = 0.0f;
    Color colour;
  };
  void freeze(int ticks);
  void burst(Vector2 pos, Vector2 dir, int count, float speed, Color a, Color b);
  float roll(); // 0 to 1

  std::array<Chip, 160> m_chips{};
  size_t m_next = 0;
  unsigned m_rolls = 0;
  int m_freeze = 0;
  float m_lastFreeze = -10.0f;
  Vector2 m_kick{0, 0}; // px, the camera thrown the way of the blow
  Vector2 m_starAt{0, 0};
  float m_star = 0.0f;  // seconds left of the flash where it landed
  float m_trauma = 0.0f, m_hurt = 0.0f, m_time = 0.0f;
};
