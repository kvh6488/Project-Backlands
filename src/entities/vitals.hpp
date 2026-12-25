#pragma once

#include <algorithm>

// ============================================================================
// Vitals — health and stamina, each a share of a full bar
// ============================================================================
// Walking is free. Sprinting and swinging spend stamina, and it comes back in
// seconds once neither has happened for a moment. Emptying the bar leaves the
// player winded: no sprinting until some of it is back, so the last sprint is
// a decision. Health only comes back from items. At zero the run is over.
//
// Rates are per second of game time, so a scripted run and a played one agree.
// ============================================================================
struct Vitals {
  static constexpr float kSprintSeconds = 8.0f; // a full bar of sprinting
  static constexpr float kRefillSeconds = 5.0f; // empty to full
  static constexpr float kRefillDelay = 0.6f;   // after the last effort
  static constexpr float kWindedUntil = 0.3f;

  static constexpr float kSwingCost = 0.04f;
  static constexpr float kPryCost = 0.5f;     // stamina, to pry a hatch open
  static constexpr float kPushStamina = 0.5f; // to push a shut one from below
  static constexpr float kPushDamage = 0.35f; // health, whether it gives or not
  static constexpr float kFallDamage = 0.2f;  // health, down a sinkhole
  static constexpr float kMushroomHeal = 0.2f;
  static constexpr float kHealSeconds = 0.5f; // to eat it, slowed and unable to swing
  static constexpr float kRadiationSeconds = 120.0f; // a full bar of health

  float health = 1.0f;
  float stamina = 1.0f;
  bool winded = false;

  void update(float dt, bool sprinting) {
    if (sprinting) {
      stamina -= dt / kSprintSeconds;
      m_sinceEffort = 0.0f;
    } else if ((m_sinceEffort += dt) > kRefillDelay) {
      stamina += dt / kRefillSeconds;
    }
    stamina = std::clamp(stamina, 0.0f, 1.0f);
    if (stamina <= 0.0f)
      winded = true;
    else if (stamina >= kWindedUntil)
      winded = false;
  }

  // Spends `cost` if there is that much; an effort is all or nothing.
  bool spend(float cost) {
    if (stamina < cost)
      return false;
    stamina -= cost;
    m_sinceEffort = 0.0f;
    return true;
  }
  void hurt(float amount) { health = std::max(0.0f, health - amount); }
  void heal(float amount) { health = std::min(1.0f, health + amount); }
  bool dead() const { return health <= 0.0f; }

private:
  float m_sinceEffort = 10.0f;
};
