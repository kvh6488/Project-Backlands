#pragma once

#include <algorithm>

// ============================================================================
// Vitals — health and stamina, each a share of a full bar
// ============================================================================
// The first, plain version (roadmap Phase 6): enough to test what opening a
// hatch and falling down a hole cost. Phase 7 adds food, sleep and death, and
// until it does health cannot reach zero.
//
// Stamina drains while walking and comes back only while standing still. At
// zero the player drags along at half speed and can do no heavy work. Rates
// are per second of game time, so a scripted run and a played one agree.
// ============================================================================
struct Vitals {
  static constexpr float kWalkSeconds = 300.0f; // a full bar of walking
  static constexpr float kRestSeconds = 180.0f; // empty to full, standing
  static constexpr float kTiredSpeed = 0.5f;
  static constexpr float kMinHealth = 0.05f;

  static constexpr float kPryCost = 0.5f;     // stamina, to pry a hatch open
  static constexpr float kPushStamina = 0.5f; // to push a shut one from below
  static constexpr float kPushDamage = 0.35f; // health, whether it gives or not
  static constexpr float kFallDamage = 0.2f;  // health, down a sinkhole
  static constexpr float kMushroomHeal = 0.2f;

  float health = 1.0f;
  float stamina = 1.0f;

  void update(float dt, bool walking) {
    stamina += walking ? -dt / kWalkSeconds : dt / kRestSeconds;
    stamina = std::clamp(stamina, 0.0f, 1.0f);
  }
  bool exhausted() const { return stamina <= 0.0f; }

  // Spends `cost` if there is that much; heavy work is all or nothing.
  bool spend(float cost) {
    if (stamina < cost)
      return false;
    stamina -= cost;
    return true;
  }
  void hurt(float amount) { health = std::max(kMinHealth, health - amount); }
  void heal(float amount) { health = std::min(1.0f, health + amount); }
};
