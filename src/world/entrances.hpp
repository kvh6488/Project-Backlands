#pragma once

#include "world/climate.hpp"
#include "world/island.hpp"
#include <cstdint>
#include <vector>

// ============================================================================
// Entrances — where the two worlds meet (roadmap Phase 6)
// ============================================================================
// Two questions, both answered as pure functions of the island:
//
//   1. WHERE ON THE SURFACE? placeEntrances puts 4-6 on the island: one of
//      each type, and any extra ones hatches. (An island with no wetland far
//      enough out gets a hatch in place of its sinkhole.) The method is dart throwing:
//      shuffle every eligible coarse cell once, then for each entrance walk
//      the list and take the first cell that meets all its rules. Each cell
//      is tried at most once per entrance, so it always ends: O(N) per
//      entrance over ~45k cells, and the cheap array tests come before the
//      one real terrain sample. If nothing fits, the distance rules relax a
//      step rather than the entrance going missing.
//
//      The lift is on a mountain near the middle of the map, and no other
//      entrance is nearer to it.
//
//   2. WHERE IN THE MAZE? mazeCellUnder scales the box around the eligible
//      land onto the maze's grid. Both axes are scaled by monotonic
//      functions, so west stays west and north stays north. Underworld then
//      snaps that cell to a real room.
//
// The maze's shifting strips are never re-carved where a landing room stands,
// so the ground above a strip is not used: its nearest permanent room would
// be up to 23 cells away, against ~5 elsewhere.
//
// SEASONS. Snow lying on a hatch or vent buries it, and a storm floods the
// ones on low ground (byWater) while it lasts. A drought can expose one more, on
// a lake bed (exposeOnLakeBed), which is flooded whenever the lake is there.
// The ground under each is read once, when it is placed, so asking what the
// season does to it (shutBy) costs no terrain lookups.
//
// What the player has done to an entrance (discovered, opened) and what the
// season is doing to it (shut) are the only mutable parts, and live in the
// Overworld with the rest of the changes.
// ============================================================================
enum class EntranceType : uint8_t { HATCH, VENT, LIFT, SINKHOLE, COUNT };

const char *entranceId(EntranceType t);

struct Footprint {
  int w, h;   // tiles
  bool solid; // a sinkhole is walked into; the rest stand in the way
};
constexpr Footprint footprintOf(EntranceType t) {
  switch (t) {
  case EntranceType::HATCH: return {2, 2, true};
  case EntranceType::VENT: return {1, 1, true};
  case EntranceType::LIFT: return {5, 1, true}; // the rock it is set in
  default: return {3, 3, false};
  }
}

// What the season has put on top of an entrance.
enum class Shut : uint8_t { NO, SNOW, FLOOD };

inline const char *shutId(Shut s) {
  return s == Shut::SNOW ? "SNOW" : s == Shut::FLOOD ? "FLOOD" : "NO";
}

struct Entrance {
  EntranceType type;
  int x, y; // the footprint's top-left tile
  // The player has been within kDiscoverReach of it.
  bool discovered = false;
  // Pried or unscrewed from above, and open since.
  bool opened = false;
  // Calendar::seasonCount() of the last failed push from below. It will not
  // give again that season. -1 if never.
  int jammedSeason = -1;
  Shut shut = Shut::NO; // Overworld::setDate keeps it up to date

  // The ground it stands on.
  Biome ground = Biome::GRASSLAND;
  float temperature = 1.0f; // base t0, for the snow
  bool byWater = false;     // a storm floods it
  bool lakeBed = false;     // only out of the water in a drought
  uint8_t shallow = 0;      // then: the deepest tile of bed it needs dry

  bool floodsInStorm() const {
    return byWater && !lakeBed &&
           (type == EntranceType::HATCH || type == EntranceType::VENT);
  }
  bool canPass() const { return opened && shut == Shut::NO; }
  // At the bottom of a lake: not to be seen, found or walked into.
  bool underwater() const { return lakeBed && shut == Shut::FLOOD; }

  // Where the player stands after coming up: just below it, in the middle.
  int arriveX() const { return x + footprintOf(type).w / 2; }
  int arriveY() const { return y + footprintOf(type).h; }
  // The middle of the footprint, in tiles.
  float centreX() const { return x + footprintOf(type).w / 2.0f; }
  float centreY() const { return y + footprintOf(type).h / 2.0f; }
  // Tiles from (tx, ty) to the nearest footprint tile, diagonals counting 1.
  int distanceTo(int tx, int ty) const;
  // Tiles no tree or bush may stand on: a margin all round, and a deeper one
  // below, where a tree's crown would reach up over the entrance.
  bool keepsClear(int tx, int ty) const;
};

// The box around the ground entrances may use, inclusive, in tiles.
struct LandBounds {
  int x0, y0, x1, y1;
};

// Where an entrance should come out below, before snapping to a room.
struct LandingWish {
  EntranceType type;
  int cx, cy; // maze cells
};

namespace entrances {

inline constexpr int kMinCount = 4, kMaxCount = 6;
inline constexpr int kOceanMargin = 50;     // tiles of land to the sea
inline constexpr int kMinSpacing = 500;     // tiles between any two
// The nearest one to the spawn is between these many tiles away. The lift is
// left out of this: the spawn is itself near the middle of the map.
inline constexpr int kNearestMin = 700, kNearestMax = 1000;
inline constexpr float kCoastalKeep = 0.25f; // coastal ground is less common
inline constexpr float kLiftReach = 300.0f; // the lift, from the map's middle
inline constexpr int kDiscoverReach = 5;    // tiles
inline constexpr int kFloodReach = 25;      // tiles from water; 1 in 3 are
inline constexpr float kFloodShuts = 0.5f;  // the weather::floodLevel that does
inline constexpr int kLakeBedChance = 45;   // percent, per drought
inline constexpr int kClearance = 2;        // tiles around it kept free of props
inline constexpr int kClearanceBelow = 6;   // and this many below it

LandBounds eligibleBounds(const IslandMap &map);

// May an entrance of this type stand with its middle on this tile? Terrain
// only: the distance rules are placeEntrances' business.
bool groundSuits(const Island &island, EntranceType type, int x, int y);

std::vector<Entrance> place(const Island &island);

// What the season does to it on this date.
Shut shutBy(const Entrance &e, const Climate &climate, const Calendar &cal,
            float droughtLevel, float floodLevel);

// Rolls whether the drought of season `season` exposes an entrance, and if so
// sets `out` to a hatch or vent on the dried bed of any lake.
bool exposeOnLakeBed(const Island &island, const std::vector<Entrance> &others,
                     int season, Entrance &out);

// The maze cell under tile (x, y). Clamped, so ground just outside the box
// still maps to the maze's edge.
void mazeCellUnder(const LandBounds &land, float x, float y, int mazeW,
                   int mazeH, int &cx, int &cy);

std::vector<LandingWish> landingWishes(const Island &island,
                                       const std::vector<Entrance> &list,
                                       int mazeW, int mazeH);

} // namespace entrances
