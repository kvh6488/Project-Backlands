#pragma once

#include "entities/player_event.hpp"
#include <algorithm>
#include <vector>

// ============================================================================
// Trip — what magic mushrooms do, as timers
// ============================================================================
// Each mushroom kicks in 40 s after it is eaten and adds 90 s. The last 20 s
// before the first one lands fade the effect in, the last 20 s of the trip
// fade it out. Five in one trip is a ten-second blackout.
// ============================================================================
class Trip {
public:
  void eat(std::vector<PlayerEvent> &events) {
    m_kickIns.push_back(40.0f);
    events.push_back(PlayerEvent::MAGIC_MUSHROOM_EATEN);
    if (++m_eaten == 3)
      events.push_back(PlayerEvent::THIRD_MUSHROOM);
  }

  void update(float dt, std::vector<PlayerEvent> &events) {
    if (passingOut()) {
      const float before = m_blackout;
      m_blackout = std::max(0.0f, m_blackout - dt);
      if (before > 5.0f && m_blackout <= 5.0f) {
        events.push_back(PlayerEvent::PASSED_OUT);
        const float left = m_blackout;
        *this = Trip{};
        m_blackout = left;
      }
      return;
    }
    for (size_t i = 0; i < m_kickIns.size();) {
      m_kickIns[i] -= dt;
      if (m_kickIns[i] > 0.0f) {
        ++i;
        continue;
      }
      m_kickIns.erase(m_kickIns.begin() + i);
      m_left += 90.0f;
      if (++m_landed == 1)
        events.push_back(PlayerEvent::TRIP_FULL);
      if (m_landed >= 5) {
        m_blackout = 10.0f;
        return;
      }
    }
    if (m_left > 0.0f) {
      m_left -= dt;
      if (m_left <= 0.0f) {
        m_left = 0.0f;
        m_eaten = m_landed = 0;
        m_fadingIn = false;
        events.push_back(PlayerEvent::TRIP_OVER);
      }
    }
    if (!m_fadingIn && m_left <= 0.0f && soonest() <= 20.0f) {
      m_fadingIn = true;
      events.push_back(PlayerEvent::TRIP_COMING);
    }
  }

  // 0 sober, 1 the full trip.
  float strength() const {
    if (passingOut())
      return m_blackout > 5.0f ? 1.0f : 0.0f;
    if (m_left > 0.0f)
      return m_left < 20.0f && m_kickIns.empty() ? m_left / 20.0f : 1.0f;
    return soonest() <= 20.0f ? 1.0f - soonest() / 20.0f : 0.0f;
  }
  bool passingOut() const { return m_blackout > 0.0f; }
  float blackoutLeft() const { return m_blackout; }

  // The debug panel's: straight to the full trip through the same event the
  // real one raises, or straight out of it.
  void force(float seconds, std::vector<PlayerEvent> &events) {
    end();
    m_fadingIn = false;
    m_left = seconds;
    events.push_back(PlayerEvent::TRIP_FULL);
  }
  void end() {
    m_kickIns.clear();
    m_left = m_blackout = 0.0f;
  }

private:
  float soonest() const {
    float t = 999.0f;
    for (float k : m_kickIns)
      t = std::min(t, k);
    return t;
  }

  std::vector<float> m_kickIns; // seconds until each one eaten lands
  float m_left = 0.0f;          // of the trip
  float m_blackout = 0.0f;
  int m_eaten = 0, m_landed = 0; // this trip
  bool m_fadingIn = false;
};
