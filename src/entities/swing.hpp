#pragma once

#include <algorithm>
#include <raylib.h>

// ============================================================================
// Swing — one attack with a held weapon, as a timer
// ============================================================================
// Weight is in the timing. The bat is first drawn BACK, then comes round
// slowly and ends fast, then carries on past where it was aimed:
//
//   |-- wind-up --|---- sweep ----|------ follow-through ------|  rest
//   0          kWindup     kWindup+kSweep                   kLength   kEvery
//
// angle() is that whole motion, in degrees from the aim, and it is the only
// description of it: the renderer draws the bat there, and a mob is hit on the
// tick the bat reaches it. So what is seen is what connects.
//
// A click during a swing is kept for a moment and starts the next one, so
// steady clicking gives steady blows.
// ============================================================================
struct Swing {
  static constexpr float kWindup = 0.10f, kSweep = 0.11f;
  static constexpr float kLength = 0.42f; // the animation
  static constexpr float kEvery = 0.46f;  // from one swing to the next
  static constexpr float kBuffer = 0.18f; // how long an early click is kept
  static constexpr float kReach = 46.0f;  // px, from his middle to a mob's edge
  static constexpr float kArc = 150.0f;   // degrees, centred on the aim
  static constexpr float kBack = 38.0f;   // degrees drawn back before the arc
  static constexpr float kPast = 26.0f;   // and carried on after it
  static constexpr float kDamage = 1.0f;  // mob health is counted in bat hits

  float time = kEvery;       // since this one began
  Vector2 aim{0.0f, 1.0f};   // unit vector
  int id = 0;                // tells one swing from the next: a mob is hit once by each

  void update(float dt) { time += dt; }
  bool ready() const { return time >= kEvery; }
  bool showing() const { return time < kLength; }
  bool sweeping() const { return time >= kWindup && time < kWindup + kSweep; }
  // A tick longer than the sweep, so that the end of the arc counts.
  bool hitting() const { return time >= kWindup && time < kWindup + kSweep + 0.02f; }
  // Forehand, then backhand.
  float side() const { return id % 2 ? 1.0f : -1.0f; }

  // Where the bat is `t` seconds in: degrees from the aim, from -kArc/2 round
  // to +kArc/2, before side() is applied.
  static float angle(float t) {
    constexpr float from = -kArc / 2.0f, to = kArc / 2.0f;
    if (t < kWindup) {
      const float left = 1.0f - t / kWindup;
      return from - kBack * (1.0f - left * left);
    }
    if (t < kWindup + kSweep) {
      const float u = (t - kWindup) / kSweep;
      return from - kBack + (to - from + kBack) * u * u;
    }
    const float left =
        std::max(0.0f, 1.0f - (t - kWindup - kSweep) / (kLength - kWindup - kSweep));
    return to + kPast * (1.0f - left * left * left);
  }

  void begin(Vector2 dir) {
    time = 0.0f;
    aim = dir;
    ++id;
  }
};
