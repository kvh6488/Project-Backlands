#pragma once

#include "world/calendar.hpp"
#include "world/climate.hpp"
#include "world/entrances.hpp"
#include "world/landmarks.hpp"
#include "world/generators/poisson.hpp"
#include "world/island.hpp"
#include "world/world.hpp"
#include <array>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Things that grow or lie on a tile. Not items: a prop is scenery, generated
// rather than placed, and never goes in the bag (felling a tree for wood is a
// later phase's recipe, not a pickup).
enum class PropType : uint8_t { NONE, TREE, PINE, BUSH, ROCK, REEDS, COUNT };

inline bool propIsSolid(PropType p) {
  return p == PropType::TREE || p == PropType::PINE || p == PropType::ROCK;
}

inline const char *propId(PropType p) {
  switch (p) {
  case PropType::TREE: return "TREE";
  case PropType::PINE: return "PINE";
  case PropType::BUSH: return "BUSH";
  case PropType::ROCK: return "ROCK";
  case PropType::REEDS: return "REEDS";
  default: return "NONE";
  }
}

struct Prop {
  int x, y;      // tile, wrapped into the world
  float px, py;  // the Poisson point it grew from, in world tiles
  PropType type;
  // A per-tile hash byte. The renderer turns it into a sprite (which species,
  // which size), so the world never names a picture.
  uint8_t variant;
};

// ============================================================================
// Overworld — the island as a World: chunks, props, and what the player changed
// ============================================================================
// TWO RESOLUTIONS. The Island holds the whole-island answers (coarse grid,
// built once). Fine detail lives in 32x32-tile CHUNKS, generated on demand
// from (seed, chunk) and dropped once the camera is far away. Same inputs,
// same chunk - so memory depends on the view, not the world: ~50 chunks
// cached whether the world is 3k or 8k tiles across.
//
// THE CHANGE RECORD. Regenerating a chunk would undo whatever the player did
// to it, so changes live outside the chunks in a sparse map keyed by tile
// (the same pattern as Maze::m_itemStates) and are re-applied every time a
// chunk is built. A felled tree stays felled however often its chunk is
// evicted. Dropped items use the same idea: a sparse map, never evicted.
//
// SCATTER. Props come from Poisson-disc points (poisson.hpp), thinned by a
// per-biome density roll. Each chunk samples its own points, which on their
// own would crowd each other at chunk borders. So a chunk also samples its
// eight neighbours, and drops any point within r of a neighbour's point when
// that neighbour has priority (lower chunk index). Whichever chunk is built
// first, both sides agree on who yields, so the spacing holds across borders
// and no chunk depends on another's build order.
//
// COST. Sampling is ~70 % of a chunk build, and each chunk's points are read
// by up to five builds (its own and four neighbours'), so point sets are
// memoised by chunk key, apart from the chunks - a set depends only on
// (seed, chunk). And a chunk is built in the tick that first needs it, so
// prefetchAround builds the ring just outside the view one chunk per tick
// ahead of the player: a border crossing finds its chunks already there
// instead of building two or three inside one frame.
//
// SEASONS. Nothing in a chunk depends on the date. A chunk keeps each tile's
// base temperature, and the Climate turns that plus a Calendar into degrees
// and snow on the fly - so a chunk built in summer is still right in winter,
// and every tree stands on the same tile all year.
//
// ENTRANCES to the maze (world/entrances.hpp) are placed once, when the island
// is built; chunks only keep their props off them. So are the landmarks
// (world/landmarks.hpp), most of which stand by one.
//
// LOOSE STICKS are not stored at all. Whether a forest tile has one is a hash
// of the tile, and picking it up records the day; it is back kStickRegrowDays
// later. They read as ordinary items through getItem.
// ============================================================================
class Overworld final : public World {
public:
  explicit Overworld(uint32_t seed, const IslandConfig &cfg = IslandConfig{});

  static constexpr int kChunk = IslandConfig::kChunk;
  // Minimum spacing between props, in tiles. >= sqrt(2), so no two props
  // ever share a tile.
  static constexpr float kPropSpacing = 2.0f;
  // Props keep this many tiles (Chebyshev) clear around the spawn.
  static constexpr int kSpawnClearance = 2;

  // About one forest tile in this many has a loose stick.
  static constexpr uint32_t kStickRarity = 115;
  static constexpr int kStickRegrowDays = 3;

  const Island &island() const { return m_island; }
  const Climate &climate() const { return m_climate; }
  int spawnX() const { return m_island.spawnX(); }
  int spawnY() const { return m_island.spawnY(); }

  // Per-tile queries, served from the chunk cache. Any int is valid; tiles
  // wrap.
  Biome biomeAt(int x, int y) const;
  float heightAt(int x, int y) const;
  uint8_t shadeAt(int x, int y) const; // TileSample::shade
  uint8_t flowAt(int x, int y) const;  // TileSample::flow
  uint8_t driftAt(int x, int y) const; // TileSample::drift
  // Is this lake tile dried out by a drought today?
  bool dryBedAt(int x, int y) const;
  float temperatureAt(int x, int y) const; // base t0, season-free

  // The season's view of a tile, from the Climate: degrees C now (the daily
  // swing included), whether snow lies there, and whether its water is ice.
  float celsiusAt(int x, int y, const Calendar &cal) const;
  bool snowAt(int x, int y, const Calendar &cal) const;
  bool frozenAt(int x, int y, const Calendar &cal) const;
  PropType propAt(int x, int y) const;
  // The full record of the prop on a tile, or null. Valid until its chunk is
  // evicted by retainAround - read it, do not keep it.
  const Prop *findProp(int x, int y) const;
  // The props of one chunk, after the change record. cx, cy wrap. The
  // reference lives until the chunk is evicted by retainAround.
  const std::vector<Prop> &chunkProps(int cx, int cy) const;

  // Removes the prop on a tile, through the change record. False if there
  // was none.
  bool removeProp(int x, int y);
  int changeCount() const { return (int)m_removedProps.size(); }

  // --- Entrances to the maze ---
  std::vector<Entrance> &entrances() { return m_entrances; }
  const std::vector<Entrance> &entrances() const { return m_entrances; }
  // What stands about on the island, most of it near an entrance.
  const std::vector<Landmark> &landmarks() const { return m_landmarks; }

  // Adds the one this summer's drought exposes, if it does. It stays for good,
  // and is under water whenever there is no drought.
  bool exposeLakeBed(int season);
  // Index of the nearest entrance within `reach` tiles of a tile, or -1. One
  // at the bottom of a lake does not count.
  int entranceNear(int x, int y, int reach) const;

  // Moves the surface to this date: what has grown back, whether the lakes
  // are low, and which entrances the season shuts. A hatch that is shut loses
  // the stick propping it. Run::advance calls it every tick.
  void setDate(const Calendar &cal);
  // How high floodwater stands on the entrances it reaches, 0-1.
  float floodLevel() const { return m_floodLevel; }
  bool drought() const { return m_droughtLevel > 0.0f; }

  // Drops cached chunks more than `radius` chunks (Chebyshev, wrap-aware)
  // from the chunk holding tile (x, y). They regenerate identically on demand.
  // Point sets are kept one chunk further, for the neighbour reads.
  void retainAround(int x, int y, int radius);
  int cachedChunkCount() const { return (int)m_chunks.size(); }

  // Builds up to `budget` uncached chunks within `radius` (Chebyshev) of the
  // chunk holding tile (x, y), nearest ring first. Returns how many it built.
  int prefetchAround(int x, int y, int radius, int budget);

  // Floor division: tile -1 is in chunk -1, not chunk 0.
  static int chunkOf(int tile) {
    return tile >= 0 ? tile / kChunk : -((-tile + kChunk - 1) / kChunk);
  }

  // --- World contract ---
  // Trees, pines and rocks block; so do landmarks, entrances (but not a sinkhole) and
  // any placed item, though not a loose stick. Water does not -
  // there is no swimming or boat yet, and the wrap-seam scenario has to walk
  // across open sea.
  bool isSolid(int x, int y) const override;
  ItemType getItem(int x, int y) const override;
  void setItem(int x, int y, ItemType type) override;
  int getItemState(int x, int y) const override;
  bool findNearestEmptyItemCell(int startX, int startY, int maxRadius,
                                int &outX, int &outY) const override;

  Overworld *asOverworld() override { return this; }
  const Overworld *asOverworld() const override { return this; }

private:
  struct Chunk {
    std::array<Biome, kChunk * kChunk> biome;
    std::array<float, kChunk * kChunk> height;
    std::array<uint8_t, kChunk * kChunk> shade;
    std::array<uint8_t, kChunk * kChunk> flow;
    std::array<uint8_t, kChunk * kChunk> drift;
    std::array<uint8_t, kChunk * kChunk> shallow;
    std::array<float, kChunk * kChunk> temperature;
    std::array<int16_t, kChunk * kChunk> propIndex; // into props, or -1
    std::vector<Prop> props;
  };

  int tileIndex(int x, int y) const { return wrapY(y) * m_width + wrapX(x); }
  int chunkKey(int cx, int cy) const;
  const Chunk &chunk(int cx, int cy) const;
  Chunk build(int cx, int cy) const;
  const std::vector<poisson::Point> &points(int cx, int cy) const;
  void applyChanges(int cx, int cy, Chunk &c) const;
  PropType rollProp(Biome b, uint8_t shade, int x, int y, uint8_t &variant) const;

  bool looseStick(int x, int y) const;

  Island m_island;
  Climate m_climate;
  std::vector<Entrance> m_entrances;
  std::vector<Landmark> m_landmarks;
  int m_day = 0;
  float m_floodLevel = 0.0f;   // weather::floodLevel
  float m_droughtLevel = 0.0f; // weather::droughtLevel
  int m_chunksAcross;

  // A cache: filling it on a const query does not change what the world IS,
  // which is why it may be mutable.
  mutable std::unordered_map<int, Chunk> m_chunks;
  // Each chunk's Poisson candidates, in its own frame, by chunk key.
  mutable std::unordered_map<int, std::vector<poisson::Point>> m_points;

  // The change record: tiles whose generated prop the player removed. Placed
  // props (a campfire, a shelter) will join it as a second map when they exist.
  std::unordered_set<int> m_removedProps;

  // Loose sticks taken: tile -> the day it was picked up.
  std::unordered_map<int, int> m_takenSticks;

  std::unordered_map<int, ItemType> m_items;
  std::unordered_map<int, int> m_itemStates;
};
