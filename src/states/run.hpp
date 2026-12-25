#pragma once

#include "core/capture.hpp"
#include "core/rng.hpp"
#include "entities/player.hpp"
#include "world/calendar.hpp"
#include "world/overworld.hpp"
#include "world/underworld.hpp"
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
      m_overworld->setDay(calendar.day());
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

  // One tick of run time. Every state calls this exactly once per update, so
  // the clock runs at one rate in both worlds. Anything that must carry on
  // whichever world the player is in belongs here, not in a state's update.
  // `ticks` is only ever above 1 for the debug panel's clock speed.
  void advance(int ticks = 1) {
    calendar.advance(ticks);
    if (!m_overworld)
      return;
    m_overworld->setDay(calendar.day());
    if (stirDay < 0 && entrancesUnlocked()) {
      for (const Entrance &e : m_overworld->entrances())
        if (e.discovered)
          stirDay = calendar.day();
    }
  }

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
    stirDay = entryDay = -1;
    saidLisa = false;
  }

  // The clock's half of a state's snapshot - the same in both worlds.
  void snapshotClock(Telemetry &out) const {
    out.day = calendar.day();
    out.season = seasonId(calendar.season());
    out.dayOfSeason = calendar.dayOfSeason();
    out.timeOfDay = calendar.timeOfDay();
    out.yearDay = (float)calendar.yearDay();
  }

private:
  std::unique_ptr<Underworld> m_underworld;
  std::unique_ptr<Overworld> m_overworld;
};
