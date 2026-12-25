#include "world/entrances.hpp"
#include "core/debug_log.hpp"
#include "core/rng.hpp"
#include "world/underworld.hpp"
#include "world/weather.hpp"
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

// Fills in the ground under a freshly placed entrance.
Entrance stoodOn(const Island &island, Entrance e) {
  const int mx = (int)e.centreX(), my = (int)e.centreY();
  const TileSample s = island.sample(mx, my);
  e.ground = s.biome;
  e.temperature = s.temperature;
  e.byWater = s.biome == Biome::WETLAND;
  for (int dy = -kFloodReach; dy <= kFloodReach && !e.byWater; ++dy)
    for (int dx = -kFloodReach; dx <= kFloodReach && !e.byWater; ++dx)
      e.byWater = isWater(island.sample(mx + dx, my + dy).biome);
  return e;
}

// Fisher-Yates by hand: std::shuffle may differ between standard libraries.
void shuffle(std::vector<int> &cells, std::mt19937 &gen) {
  for (size_t i = cells.size(); i > 1; --i)
    std::swap(cells[i - 1], cells[gen() % i]);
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
    suits = b == Biome::MOUNTAIN;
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
  shuffle(cells, gen);

  // The sinkhole first, because wetland is scarce. Then the lift, nearer the
  // middle of the map than the sinkhole, and the rest farther out than the
  // lift: that is what makes it the nearest of them all.
  std::vector<EntranceType> wanted = {EntranceType::SINKHOLE, EntranceType::LIFT,
                                      EntranceType::HATCH, EntranceType::VENT};
  const int count = rng::range(gen, kMinCount, kMaxCount);
  while ((int)wanted.size() < count)
    wanted.push_back(EntranceType::HATCH);

  const float middle = map.n * IslandConfig::kCoarse / 2.0f;
  float liftFromMiddle = 0.0f;     // everything after the lift is farther
  float nearestToMiddle = kLiftReach; // and the lift nearer than this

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
        if ((type != EntranceType::LIFT && home < rules.nearestMin) || (nearest && home > rules.nearestMax))
          continue;
        const float centre = std::hypot(x - middle, y - middle);
        if (type == EntranceType::LIFT ? centre >= nearestToMiddle
                                       : centre <= liftFromMiddle)
          continue;
        if (std::any_of(out.begin(), out.end(), [&](const Entrance &e) {
              return std::hypot(e.centreX() - x, e.centreY() - y) < rules.spacing;
            }))
          continue;
        if (rules.avoidStrips && aboveShiftingStrip(land, x, y))
          continue;
        if (!groundSuits(island, type, x, y))
          continue;
        // A per-cell coin, so it does not depend on how many cells were tried
        // before this one.
        if (island.sample(x, y).biome == Biome::COASTAL &&
            noise::unit(x, y, island.seed() ^ (0xe17a9cu + (uint32_t)type)) > kCoastalKeep)
          continue;
        const Footprint f = footprintOf(type);
        out.push_back(stoodOn(island, {type, x - f.w / 2, y - f.h / 2}));
        // A few tiles of slack: a footprint's middle is not its cell's.
        if (type == EntranceType::LIFT)
          liftFromMiddle = centre + 4.0f;
        nearestToMiddle = std::min(nearestToMiddle, centre - 4.0f);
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

Shut shutBy(const Entrance &e, const Climate &climate, const Calendar &cal,
            float droughtLevel, float floodLevel) {
  if (e.type != EntranceType::HATCH && e.type != EntranceType::VENT)
    return Shut::NO;
  if (e.lakeBed)
    return weather::driesOut(e.shallow, droughtLevel) ? Shut::NO : Shut::FLOOD;
  if (climate.snow(e.temperature, e.ground, cal.yearDay()))
    return Shut::SNOW;
  if (e.floodsInStorm() && floodLevel >= kFloodShuts)
    return Shut::FLOOD;
  return Shut::NO;
}

bool exposeOnLakeBed(const Island &island, const std::vector<Entrance> &others,
                     int season, Entrance &out) {
  std::mt19937 gen = rng::make(island.seed(), rng::Stream::DROUGHT, (uint32_t)season);
  if (rng::range(gen, 1, 100) > kLakeBedChance)
    return false;
  const EntranceType type = rng::range(gen, 0, 1) ? EntranceType::HATCH : EntranceType::VENT;

  // Any lake: every coarse cell of open lake, in random order, and the first
  // whose middle has dry bed all round.
  const IslandMap &map = island.map();
  std::vector<int> cells;
  for (int c = 0; c < map.n * map.n; ++c)
    if (map.lake[c] >= 0 && !map.lakeSwamp[map.lake[c]])
      cells.push_back(c);
  shuffle(cells, gen);
  const int k = IslandConfig::kCoarse;
  const Footprint f = footprintOf(type);
  for (int c : cells) {
    const int x = (c % map.n) * k + k / 2, y = (c / map.n) * k + k / 2;
    Entrance e{type, x, y};
    bool dry = std::none_of(others.begin(), others.end(), [&](const Entrance &o) {
      return o.distanceTo(x, y) < 2 * kDiscoverReach;
    });
    uint8_t deepest = 255;
    // One tile of bed around it, two below for whoever climbs out.
    for (int ty = y - 1; ty <= y + f.h + 1 && dry; ++ty)
      for (int tx = x - 1; tx <= x + f.w && dry; ++tx) {
        const uint8_t shallow = island.sample(tx, ty).shallow;
        deepest = std::min(deepest, shallow);
        dry = shallow != 0;
      }
    if (!dry)
      continue;
    out = stoodOn(island, e);
    out.lakeBed = true;
    out.shallow = deepest;
    return true;
  }
  return false;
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
