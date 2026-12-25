#include "world/entrances.hpp"
#include "core/debug_log.hpp"
#include "core/rng.hpp"
#include "world/underworld.hpp"
#include <algorithm>
#include <cmath>

const char *entranceId(EntranceType t) {
  switch (t) {
  case EntranceType::HATCH: return "HATCH";
  case EntranceType::VENT: return "VENT";
  case EntranceType::LIFT: return "LIFT";
  case EntranceType::SINKHOLE: return "SINKHOLE";
  default: return "NONE";
  }
}

int Entrance::distanceTo(int tx, int ty) const {
  const Footprint f = footprintOf(type);
  const int dx = std::max({x - tx, 0, tx - (x + f.w - 1)});
  const int dy = std::max({y - ty, 0, ty - (y + f.h - 1)});
  return std::max(dx, dy);
}

bool Entrance::keepsClear(int tx, int ty) const {
  const Footprint f = footprintOf(type);
  return tx >= x - entrances::kClearance && tx < x + f.w + entrances::kClearance &&
         ty >= y - entrances::kClearance && ty < y + f.h + entrances::kClearanceBelow;
}

namespace entrances {
namespace {

// oceanDist is measured between cell centres, so a sea tile can be most of a
// cell nearer than it says; one extra cell makes the margin a guarantee.
bool farFromSea(const IslandMap &map, int c) {
  return map.oceanDist[c] >= (float)kOceanMargin / IslandConfig::kCoarse + 1.0f;
}

bool aboveShiftingStrip(const LandBounds &land, int x, int y) {
  int cx, cy;
  mazeCellUnder(land, (float)x, (float)y, Underworld::kWidth,
                Underworld::kHeight, cx, cy);
  for (const Maze::Room &z : Underworld::buildTicTacToeZones(
           Underworld::kWidth, Underworld::kHeight, Underworld::kZoneThickness))
    if (cx >= z.x - 1 && cx <= z.x + z.width && cy >= z.y - 1 &&
        cy <= z.y + z.height)
      return true;
  return false;
}

// The distance rules, in the order they are given up: first the strips, which
// only cost a longer snap below, then the distances themselves.
struct Rules {
  float nearestMin, nearestMax, spacing;
  bool avoidStrips;
};
constexpr Rules kRules[] = {
    {(float)kNearestMin, (float)kNearestMax, (float)kMinSpacing, true},
    {(float)kNearestMin, (float)kNearestMax, (float)kMinSpacing, false},
    {kNearestMin / 2.0f, kNearestMax * 1.5f, kMinSpacing / 2.0f, true},
    {0.0f, 1e9f, 60.0f, false},
};

} // namespace

LandBounds eligibleBounds(const IslandMap &map) {
  const int k = IslandConfig::kCoarse;
  LandBounds b{map.n * k, map.n * k, 0, 0};
  for (int cy = 0; cy < map.n; ++cy) {
    for (int cx = 0; cx < map.n; ++cx) {
      if (!farFromSea(map, cy * map.n + cx))
        continue;
      b.x0 = std::min(b.x0, cx * k);
      b.y0 = std::min(b.y0, cy * k);
      b.x1 = std::max(b.x1, cx * k + k - 1);
      b.y1 = std::max(b.y1, cy * k + k - 1);
    }
  }
  return b;
}

bool groundSuits(const Island &island, EntranceType type, int x, int y) {
  const Biome b = island.sample(x, y).biome;
  bool suits = false;
  switch (type) {
  case EntranceType::SINKHOLE:
    suits = b == Biome::WETLAND;
    break;
  case EntranceType::LIFT:
    suits = b == Biome::GRASSLAND || b == Biome::FOREST || b == Biome::MOUNTAIN;
    break;
  default:
    suits = !isWater(b) && b != Biome::BEACH;
  }
  if (!suits)
    return false;
  // Dry footing all round, so it neither floats nor opens onto a river.
  for (int dy = -3; dy <= 3; ++dy)
    for (int dx = -3; dx <= 3; ++dx)
      if (isWater(island.sample(x + dx, y + dy).biome))
        return false;
  return true;
}

std::vector<Entrance> place(const Island &island) {
  const IslandMap &map = island.map();
  const LandBounds land = eligibleBounds(map);
  std::mt19937 gen = rng::make(island.seed(), rng::Stream::ENTRANCES);

  std::vector<int> cells;
  for (int c = 0; c < map.n * map.n; ++c)
    if (farFromSea(map, c) && map.lake[c] < 0)
      cells.push_back(c);
  // Fisher-Yates by hand: std::shuffle may differ between standard libraries.
  for (size_t i = cells.size(); i > 1; --i)
    std::swap(cells[i - 1], cells[gen() % i]);

  // The hatch comes first among the ring rules because it is the usual early
  // entrance; the sinkhole before it because wetland is scarce.
  std::vector<EntranceType> wanted = {EntranceType::SINKHOLE, EntranceType::HATCH,
                                      EntranceType::LIFT, EntranceType::VENT};
  const int count = rng::range(gen, kMinCount, kMaxCount);
  while ((int)wanted.size() < count)
    wanted.push_back(EntranceType::HATCH);

  std::vector<Entrance> out;
  bool needNearest = true; // the first hatch is the one near the spawn
  for (size_t w = 0; w < wanted.size(); ++w) { // may grow: see below
    const EntranceType type = wanted[w];
    const bool nearest = type == EntranceType::HATCH && needNearest;
    bool placed = false;
    for (const Rules &rules : kRules) {
      // On about 1 island in 25 all the wetland is too near the spawn. A
      // sinkhole does not bend the distances: a hatch takes its place.
      if (type == EntranceType::SINKHOLE && rules.nearestMin < kNearestMin)
        break;
      for (int c : cells) {
        const int k = IslandConfig::kCoarse;
        const int x = (c % map.n) * k + k / 2, y = (c / map.n) * k + k / 2;
        const float home = std::hypot((float)(x - island.spawnX()),
                                      (float)(y - island.spawnY()));
        if (home < rules.nearestMin || (nearest && home > rules.nearestMax))
          continue;
        if (std::any_of(out.begin(), out.end(), [&](const Entrance &e) {
              return std::hypot(e.centreX() - x, e.centreY() - y) < rules.spacing;
            }))
          continue;
        if (rules.avoidStrips && aboveShiftingStrip(land, x, y))
          continue;
        // Both preferences are a per-cell coin, so they do not depend on how
        // many cells were tried before this one.
        const float coin = noise::unit(x, y, island.seed() ^ (0xe17a9cu + (uint32_t)type));
        if (type == EntranceType::LIFT && coin > map.height[c] / 0.35f)
          continue; // likelier the higher it stands
        if (!groundSuits(island, type, x, y))
          continue;
        if (island.sample(x, y).biome == Biome::COASTAL && coin > kCoastalKeep)
          continue;
        const Footprint f = footprintOf(type);
        out.push_back({type, x - f.w / 2, y - f.h / 2});
        placed = true;
        break;
      }
      if (placed)
        break;
    }
    if (nearest)
      needNearest = false;
    if (!placed && type == EntranceType::SINKHOLE)
      wanted.push_back(EntranceType::HATCH);
    else if (!placed)
      debuglog::log("ENTRANCE", "no ground on this island for a %s", entranceId(type));
  }
  return out;
}

void mazeCellUnder(const LandBounds &land, float x, float y, int mazeW,
                   int mazeH, int &cx, int &cy) {
  auto scale = [](float v, int lo, int hi, int cells) {
    const float t = hi > lo ? (v - lo) / (float)(hi - lo) : 0.5f;
    return std::clamp((int)std::floor(t * cells), 0, cells - 1);
  };
  cx = scale(x, land.x0, land.x1, mazeW);
  cy = scale(y, land.y0, land.y1, mazeH);
}

std::vector<LandingWish> landingWishes(const Island &island,
                                       const std::vector<Entrance> &list,
                                       int mazeW, int mazeH) {
  const LandBounds land = eligibleBounds(island.map());
  std::vector<LandingWish> out;
  for (const Entrance &e : list) {
    LandingWish w{e.type, 0, 0};
    mazeCellUnder(land, e.centreX(), e.centreY(), mazeW, mazeH, w.cx, w.cy);
    out.push_back(w);
  }
  return out;
}

} // namespace entrances
