#pragma once

#include "core/capture.hpp"
#include "core/debug_log.hpp"
#include "core/rng.hpp"
#include "audio/music_mix.hpp"
#include "audio/sound_cue.hpp"
#include "entities/mobs.hpp"
#include "entities/player.hpp"
#include "world/calendar.hpp"
#include "world/overworld.hpp"
#include "world/underworld.hpp"
#include "world/weather.hpp"
#include <ctime>
#include <memory>

// ============================================================================
// Run — everything that outlives a state
// ============================================================================
// One run is one life: Day 0 to death. The states are only ways of looking at
// it: MazeState and OverworldState come and go, while the seed, the clock, the
// player and BOTH WORLDS stay here. Application owns the Run and every state
// borrows it, so a world transition destroys a view, never a world -
// the tree felled on the surface is still felled after a trip below.
//
// A state places the player in its world with Player::teleport - it never
// constructs a fresh Player, which would silently wipe the bag on every
// world change.
//
// WORLDS ARE BUILT ON FIRST USE. Generating both up front would double the
// startup time for a world the player may not see for hours. Building late
// changes nothing, because each world is a function of the seed alone.
// ============================================================================
struct Run {
  // seed 0 means "pick one from the clock". Resolved here, once, so both
  // worlds of a run are built from the same number.
  explicit Run(unsigned int requestedSeed)
      : seed(requestedSeed != 0 ? requestedSeed
                                : (unsigned int)std::time(nullptr)),
        player(Vector2{0.0f, 0.0f}, AreaState::ROOM), streams(seed) {}

  unsigned int seed;
  Player player;
  // The run's one clock (world/calendar.hpp): the score, and the season.
  Calendar calendar;
  // One random stream per gameplay system (core/rng.hpp).
  rng::Streams streams;
  // Who is in the maze. Fills itself when first updated and after each shift.
  // What made a noise this tick. Application plays them, and empties it.
  std::vector<SoundCue> sounds;
  // What the music should answer. Cleared before each tick; a state that says
  // nothing gets silence.
  Mood mood;
  Mobs mobs;

  // The maze needs the island first: where its entrances stand decides which
  // rooms they come out in.
  Underworld &underworld() {
    if (!m_underworld) {
      const Overworld &above = overworld();
      m_underworld = std::make_unique<Underworld>(
          seed, entrances::landingWishes(above.island(), above.entrances(),
                                         Underworld::kWidth, Underworld::kHeight));
    }
    return *m_underworld;
  }
  Overworld &overworld() {
    if (!m_overworld) {
      m_overworld = std::make_unique<Overworld>(seed);
      m_overworld->setDate(calendar);
    }
    return *m_overworld;
  }

  // --- What opens the maze, and what starts it growing (wilderness 4.2) ---
  // Entrances can be seen from Day 0 and opened from this day on.
  static constexpr int kUnlockDay = 10;
  bool entrancesUnlocked() const { return calendar.day() >= kUnlockDay; }
  // The day the maze began to stir: entrances unlocked AND one discovered,
  // whichever came later. -1 until then. Phase 8's curve starts here.
  int stirDay = -1;
  // The day the player first went below. -1 until then.
  int entryDay = -1;

  // Things said once per run, not once per visit to a world.
  bool saidLisa = false;
  bool saidDarkCorridor = false;
  bool saidUnarmed = false;

  // One tick of run time. Every state calls this exactly once per update, so
  // the clock runs at one rate in both worlds. Anything that must carry on
  // whichever world the player is in belongs here, not in a state's update.
  // `ticks` is only ever above 1 for the debug panel's clock speed.
  //
  // `below`: the seasons run kSeasonRateBelow times as fast while the player is
  // in the maze (wilderness 4.3), the day counter does not. The extra waits
  // while extreme weather blows, so a storm lasts its minutes in both worlds.
  static constexpr int kSeasonRateBelow = 3;
  void advance(int ticks = 1, bool below = false) {
    calendar.advance(ticks);
    const bool storm = weather::at(seed, calendar).active();
    if (below && !storm)
      calendar.driftTicks += (int64_t)(kSeasonRateBelow - 1) * ticks;
    if (!m_overworld)
      return;
    m_overworld->setDate(calendar);
    exposeLakeBed();
    if (below)
      riskStick(ticks, storm);
    if (stirDay < 0 && entrancesUnlocked()) {
      for (const Entrance &e : m_overworld->entrances())
        if (e.discovered)
          stirDay = calendar.day();
    }
  }

  // The player has come down through entrance i, or is back on the surface.
  void wentDown(int entrance) {
    if (entryDay < 0)
      entryDay = calendar.day();
    const bool hatch = overworld().entrances()[entrance].type == EntranceType::HATCH;
    m_stickAtRisk = hatch && weather::at(seed, calendar).active() ? entrance : -1;
    m_ticksAtRisk = 0;
  }
  void cameUp() { m_stickAtRisk = -1; }
  // Someone who climbed down a hatch in extreme weather and is still below
  // this much later, with it still blowing, may lose the stick holding it.
  static constexpr int kSnapAfterMinutes = 5;
  static constexpr int kSnapChance = 10; // percent

  // Swaps in the worlds of another seed, keeping the player and the clock.
  // Only the surface's debug "new island" button does this. The island is
  // replaced in place, so the Overworld& that OverworldState holds stays good;
  // the maze is dropped and rebuilt on next use, so MazeState must not be live.
  void reseed(unsigned int newSeed) {
    seed = newSeed;
    streams = rng::Streams(newSeed);
    if (m_overworld)
      *m_overworld = Overworld(newSeed);
    m_underworld.reset();
    mobs = Mobs{};
    stirDay = entryDay = -1;
    m_stickAtRisk = m_droughtSeen = -1;
    saidLisa = false;
  }

  // The clock's half of a state's snapshot - the same in both worlds.
  void snapshotClock(Telemetry &out) const {
    out.day = calendar.day();
    out.season = seasonId(calendar.season());
    out.dayOfSeason = calendar.dayOfSeason();
    out.timeOfDay = calendar.timeOfDay();
    out.yearDay = (float)calendar.yearDay();
    out.driftDays = (float)calendar.driftTicks / (float)Calendar::kTicksPerDay;
    const weather::Now now = weather::at(seed, calendar);
    out.weather = weather::typeId(now.type);
    out.weatherStrength = now.strength;
    out.drought = weather::drought(seed, calendar);
  }

private:
  // Once per drought: may bare one more entrance on a lake bed, and the maze,
  // if it is already built, gets a room for it.
  void exposeLakeBed() {
    const int season = calendar.seasonCount();
    if (!m_overworld->drought() || m_droughtSeen == season)
      return;
    m_droughtSeen = season;
    if (!m_overworld->exposeLakeBed(season))
      return;
    const Entrance &e = m_overworld->entrances().back();
    debuglog::log("ENTRANCE", "the drought exposed a %s at (%d, %d)",
                  entranceId(e.type), e.x, e.y);
    if (m_underworld)
      m_underworld->addLanding(entrances::landingWishes(m_overworld->island(), {e},
                                                        Underworld::kWidth,
                                                        Underworld::kHeight)[0]);
  }

  void riskStick(int ticks, bool storm) {
    if (m_stickAtRisk < 0)
      return;
    if (!storm) { // it blew over in time
      m_stickAtRisk = -1;
      return;
    }
    m_ticksAtRisk += ticks;
    if (m_ticksAtRisk < kSnapAfterMinutes * 60 * Calendar::kTicksPerSecond)
      return;
    const bool snaps = rng::range(streams.stickSnap, 1, 100) <= kSnapChance;
    if (snaps)
      m_overworld->entrances()[m_stickAtRisk].opened = false;
    debuglog::log("ENTRANCE", "the stick %s", snaps ? "snapped" : "held");
    m_stickAtRisk = -1;
  }

  int m_stickAtRisk = -1; // an entrance, or -1
  int64_t m_ticksAtRisk = 0;
  int m_droughtSeen = -1; // the season of the last drought dealt with
  std::unique_ptr<Underworld> m_underworld;
  std::unique_ptr<Overworld> m_overworld;
};
