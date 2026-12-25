#pragma once

#include "core/rng.hpp"
#include "world/biome.hpp"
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
// It changes the temperature (celsiusShift), is seen (weather_renderer.hpp) and
// can snap the stick in a hatch (Run::advance); a storm also floods entrances
// near water (floodLevel). It does no damage until Phase 11.
//
// DROUGHT dries the shallows of every lake for the last 10 days of about
// every other summer. The lakes sink over its first day and fill again over
// its last (droughtLevel), shallowest ground first out and last back.
//
// TEMPERATURE. A blizzard and a heatwave pull the whole island their way, but
// the sea keeps the coast mild in a blizzard and the height keeps the
// mountains cool in the heat: there only a quarter of it is felt. Where snow
// lies is the season's business (world/climate.hpp) and does not move - ten
// minutes of cold do not bury a hatch.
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
inline constexpr int kFadeSeconds = 60; // to build up, and to die away
inline constexpr int kDroughtDays = 10; // the last ones of a summer
inline constexpr float kHeatwaveCelsius = 10.0f, kBlizzardCelsius = -12.0f,
                       kDroughtCelsius = 4.0f;
inline constexpr float kShelteredShare = 0.25f;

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
  const float t = std::min({1.0f, (into + 1) / fade, (e.length - into) / fade});
  return {e.type, t * t * (3.0f - 2.0f * t)}; // eased: no visible start or stop
}

// How high a storm's floodwater stands: it rises and drains with the storm.
inline float floodLevel(uint32_t seed, const Calendar &cal) {
  const Now now = at(seed, cal);
  return now.type == Type::STORM ? now.strength : 0.0f;
}

inline bool droughtIn(uint32_t seed, int season) {
  return season % 4 == (int)Season::SUMMER &&
         rng::streamSeed(seed, rng::Stream::DROUGHT, season) % 2 == 0;
}
inline bool drought(uint32_t seed, const Calendar &cal) {
  return cal.dayOfSeason() > Calendar::kDaysPerSeason - kDroughtDays &&
         droughtIn(seed, cal.seasonCount());
}

// How far the lakes have sunk: 0 full, 1 as low as they go.
inline float droughtLevel(uint32_t seed, const Calendar &cal) {
  if (!drought(seed, cal))
    return 0.0f;
  constexpr int64_t kSeason = Calendar::kDaysPerSeason * Calendar::kTicksPerDay;
  const int64_t left = kSeason - cal.seasonTicks() % kSeason;
  const int64_t into = kDroughtDays * Calendar::kTicksPerDay - left;
  const float day = (float)Calendar::kTicksPerDay;
  return std::min({1.0f, into / day, left / day});
}
// `shallow` is TileSample::shallow: 0 never dries, 255 is the lake's edge.
inline bool driesOut(uint8_t shallow, float level) {
  return shallow > 0 && level > 0.0f && shallow >= 255.0f - 254.0f * level;
}

// Degrees C the weather adds on this ground, now.
inline float celsiusShift(uint32_t seed, const Calendar &cal, Biome b) {
  const Now now = at(seed, cal);
  float shift = 0.0f;
  if (now.type == Type::BLIZZARD) {
    const bool coast = b == Biome::BEACH || b == Biome::COASTAL || b == Biome::OCEAN;
    shift = kBlizzardCelsius * now.strength * (coast ? kShelteredShare : 1.0f);
  } else {
    shift = kDroughtCelsius * droughtLevel(seed, cal) +
            (now.type == Type::HEATWAVE ? kHeatwaveCelsius * now.strength : 0.0f);
    if (b == Biome::MOUNTAIN)
      shift *= kShelteredShare;
  }
  return shift;
}

} // namespace weather
