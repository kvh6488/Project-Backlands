#pragma once

#include "core/rng.hpp"
#include "world/calendar.hpp"
#include <algorithm>

// ============================================================================
// weather — extreme weather and drought, worked out rather than stored
// ============================================================================
// Both are pure functions of (run seed, which season it is). Nothing is
// scheduled or remembered: to know if a storm is blowing, look up this
// season's event and check whether the clock is inside it. That is also why
// either world can ask, and why a seed always has the same weather.
//
// EXTREME WEATHER comes once a season, on a random day of it, for 8-12 real
// minutes: a blizzard in winter, a heatwave in summer, a storm otherwise.
// It is only seen (render/weather_renderer.hpp) and can snap the stick in a
// hatch (Run::advance); it does no damage until Phase 11.
//
// DROUGHT dries the shallows of every lake for the last 10 days of about
// every other summer.
//
// The event sits on the SEASON clock, which runs 3x while the player is in
// the maze - but not during an event (Run::advance), so it always lasts its
// real minutes, and the clock can step past its start but never over it.
// ============================================================================
namespace weather {

enum class Type : uint8_t { NONE, STORM, BLIZZARD, HEATWAVE };

inline const char *typeId(Type t) {
  switch (t) {
  case Type::STORM: return "STORM";
  case Type::BLIZZARD: return "BLIZZARD";
  case Type::HEATWAVE: return "HEATWAVE";
  default: return "NONE";
  }
}

inline constexpr int kMinMinutes = 8, kMaxMinutes = 12; // real ones
inline constexpr int kFadeSeconds = 10; // to build up, and to die away
inline constexpr int kDroughtDays = 10; // the last ones of a summer

struct Event {
  Type type;
  int64_t start, length; // on Calendar::seasonTicks()
};

// `season` is Calendar::seasonCount(): 0 is the spring the run starts in.
inline Event eventOf(uint32_t seed, int season) {
  auto roll = [&](int which, int64_t below) {
    return (int64_t)(rng::streamSeed(seed, rng::Stream::WEATHER, season * 4 + which) % below);
  };
  constexpr int64_t kMinute = 60 * Calendar::kTicksPerSecond;
  Event e;
  e.type = season % 4 == (int)Season::WINTER   ? Type::BLIZZARD
           : season % 4 == (int)Season::SUMMER ? Type::HEATWAVE
                                               : Type::STORM;
  e.length = kMinMinutes * kMinute + roll(0, (kMaxMinutes - kMinMinutes) * kMinute + 1);
  e.start = ((int64_t)season * Calendar::kDaysPerSeason + roll(1, Calendar::kDaysPerSeason)) *
                Calendar::kTicksPerDay +
            roll(2, Calendar::kTicksPerDay - e.length + 1);
  return e;
}

struct Now {
  Type type = Type::NONE;
  float strength = 0.0f; // 0-1, ramping up and down at either end
  bool active() const { return type != Type::NONE; }
};

inline Now at(uint32_t seed, const Calendar &cal) {
  const Event e = eventOf(seed, cal.seasonCount());
  const int64_t into = cal.seasonTicks() - e.start;
  if (into < 0 || into >= e.length)
    return {};
  const float fade = (float)(kFadeSeconds * Calendar::kTicksPerSecond);
  return {e.type, std::min({1.0f, (into + 1) / fade, (e.length - into) / fade})};
}

inline bool droughtIn(uint32_t seed, int season) {
  return season % 4 == (int)Season::SUMMER &&
         rng::streamSeed(seed, rng::Stream::DROUGHT, season) % 2 == 0;
}
inline bool drought(uint32_t seed, const Calendar &cal) {
  return cal.dayOfSeason() > Calendar::kDaysPerSeason - kDroughtDays &&
         droughtIn(seed, cal.seasonCount());
}

} // namespace weather
