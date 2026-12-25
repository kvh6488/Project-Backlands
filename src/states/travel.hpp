#pragma once

#include "render/player_renderer.hpp"
#include "world/entrances.hpp"
#include <algorithm>

// ============================================================================
// Travel — the walk through an entrance, as a function of time
// ============================================================================
// Going between the worlds is two halves with a state switch in the dark
// between them: LEAVING plays in the world being left and ends black, then
// ARRIVING plays in the other one and starts black. A state owns one Travel,
// gives it no input while it runs, and reads off it each tick where the
// player is, how the sprite is posed, how far the lift doors are open and how
// dark the screen is.
//
// Everything is computed from `t` alone - keyframes, not simulation - so it
// is deterministic and can be tested without a window. The poses bend the
// ordinary walk frames (slide past an opening's edge, shrink, lie flat); there is no
// climbing art.
//
//            LEAVING above          ARRIVING below
//   hatch    step on, sink          down the ladder, step off
//   vent     step in, sink          into the duct's mouth, step off
//   lift     doors, walk in, doors  doors, walk out, doors
//   sinkhole shrink and spin        drop, lie a moment, get up
// and the first three run the other way for the trip up.
// ============================================================================
class Travel {
public:
  enum class Half { NONE, LEAVING, ARRIVING };

  // `inside` is the point in the entrance (the hatch's middle, the ladder's
  // foot, the lift's cabin) and `outside` the point in front of it, in world
  // pixels. A leaving player starts wherever they stand.
  void begin(Half half, bool below, EntranceType type, int entrance,
             Vector2 outside, Vector2 inside) {
    m_half = half;
    m_below = below;
    m_type = type;
    m_entrance = entrance;
    m_outside = outside;
    m_inside = inside;
    m_t = 0.0f;
  }
  void tick(float dt) { m_t += dt; }
  void end() { m_half = Half::NONE; }

  bool active() const { return m_half != Half::NONE; }
  bool leaving() const { return m_half == Half::LEAVING; }
  bool finished() const { return m_t >= length(); }
  int entrance() const { return m_entrance; }
  EntranceType type() const { return m_type; }

  float length() const {
    switch (m_type) {
    case EntranceType::LIFT: return 2.4f;
    case EntranceType::SINKHOLE: return m_half == Half::LEAVING ? 1.1f : 1.7f;
    default: return 1.6f;
    }
  }

  Vector2 position() const {
    if (m_type == EntranceType::SINKHOLE)
      return m_half == Half::LEAVING ? mix(m_outside, m_inside, seg(0.0f, 0.5f)) : m_inside;
    return mix(m_outside, m_inside, inward());
  }

  FacingDirection facing() const {
    if (m_type == EntranceType::SINKHOLE)
      return FacingDirection::DOWN;
    if (m_type == EntranceType::LIFT) {
      // Walks in facing the back wall, then turns round.
      const bool walkingIn = m_half == Half::LEAVING && inward() < 1.0f;
      return walkingIn ? FacingDirection::UP : FacingDirection::DOWN;
    }
    if (m_half == Half::ARRIVING)
      return climb() > 0.0f && m_below ? FacingDirection::UP : FacingDirection::DOWN;
    const float dx = m_inside.x - m_outside.x, dy = m_inside.y - m_outside.y;
    if (m_below || std::abs(dy) >= std::abs(dx))
      return dy > 0.0f ? FacingDirection::DOWN : FacingDirection::UP;
    return dx > 0.0f ? FacingDirection::RIGHT : FacingDirection::LEFT;
  }

  bool walking() const {
    if (m_type == EntranceType::SINKHOLE)
      return m_half == Half::LEAVING;
    return (inward() > 0.0f && inward() < 1.0f) || climb() > 0.0f;
  }

  PlayerPose pose() const {
    PlayerPose p;
    if (m_type == EntranceType::SINKHOLE) {
      if (m_half == Half::LEAVING) {
        const float u = seg(0.25f, 1.0f);
        p.scale = 1.0f - 0.35f * u;
        p.spin = 540.0f * u;
      } else {
        // Accelerating, as a fall does; flat on landing, then up.
        const float u = seg(0.2f, 0.5f);
        p.dy = -kDropPx * (1.0f - u * u);
        p.spin = m_t < 1.3f ? 90.0f : 0.0f;
      }
      return p;
    }
    const float u = climb();
    if (m_type == EntranceType::LIFT || u <= 0.0f)
      return p;
    // Down into the ground above, up out of the room below; either way he is
    // only seen through the opening.
    if (m_type == EntranceType::HATCH) {
      p.dy = m_below ? -kLadderPx * u : (kHatchRim + 16.0f) * u;
      if (m_below)
        p.clipTop = kLadderTop;
      else
        p.clipBottom = kHatchRim;
    } else {
      p.dy = m_below ? (kDuctLintel - 16.0f) * u : (kVentSill + 16.0f) * u;
      if (m_below)
        p.clipTop = kDuctLintel;
      else
        p.clipBottom = kVentSill;
    }
    return p;
  }

  // 0 shut, 1 open.
  float liftDoors() const {
    if (m_type != EntranceType::LIFT)
      return 0.0f;
    return m_half == Half::LEAVING ? seg(0.0f, 0.4f) - seg(1.1f, 1.5f)
                                   : seg(0.8f, 1.2f) - seg(1.9f, 2.3f);
  }

  // The fade over the whole screen, 1 = black.
  float black() const {
    const float n = length();
    return m_half == Half::LEAVING   ? seg(n - 0.5f, n - 0.05f)
           : m_half == Half::ARRIVING ? 1.0f - seg(0.05f, 0.5f)
                                      : 0.0f;
  }

private:
  static constexpr float kLadderPx = 64.0f; // from its foot to clear of the wall's top
  static constexpr float kDropPx = 90.0f;   // about the height of the wall
  // Where each opening's edge is on assets/entrances.png, in canvas px from
  // the inside point (the middle of a hatch; the middle of the cell a duct
  // or vent stands on, or of the wall cell a ladder leans on). See tools/build_entrances_sheet.py.
  static constexpr float kHatchRim = 22.0f;    // the front kerb: art row 27
  static constexpr float kVentSill = 12.0f;    // art row 30 of 32
  static constexpr float kDuctLintel = -18.0f; // art row 31 of 48
  static constexpr float kLadderTop = -48.0f;   // the top of the wall

  // 0 before a, 1 after b, straight between.
  float seg(float a, float b) const {
    return std::clamp((m_t - a) / (b - a), 0.0f, 1.0f);
  }
  static Vector2 mix(Vector2 a, Vector2 b, float u) {
    return {a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u};
  }

  // How far from the outside point to the inside one.
  float inward() const {
    const bool lift = m_type == EntranceType::LIFT;
    if (m_half == Half::LEAVING)
      return lift ? seg(0.4f, 0.9f) : seg(0.0f, 0.4f);
    return lift ? 1.0f - seg(1.2f, 1.7f) : 1.0f - seg(1.1f, 1.5f);
  }
  // How far along the ladder: 0 at the lit end, 1 out of sight.
  float climb() const {
    if (m_type == EntranceType::LIFT)
      return 0.0f;
    return m_half == Half::LEAVING ? seg(0.4f, 1.4f) : 1.0f - seg(0.1f, 1.1f);
  }

  Half m_half = Half::NONE;
  bool m_below = false; // which world this half plays in
  EntranceType m_type = EntranceType::HATCH;
  int m_entrance = -1;
  Vector2 m_outside{}, m_inside{};
  float m_t = 0.0f;
};
