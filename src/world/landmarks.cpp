#include "world/landmarks.hpp"
#include "core/debug_log.hpp"
#include "core/rng.hpp"
#include <algorithm>
#include <cmath>

const char *landmarkId(LandmarkType t) {
  switch (t) {
  case LandmarkType::RUINS: return "RUINS";
  case LandmarkType::STONE_CIRCLE: return "STONE_CIRCLE";
  case LandmarkType::CAMP: return "CAMP";
  case LandmarkType::SHACK: return "SHACK";
  default: return "NONE";
  }
}

namespace {

struct Layout {
  int w, h; // tiles
  std::vector<Piece> pieces;
};

const Layout &layoutOf(LandmarkType t) {
  using K = PieceKind;
  static const Layout kLayouts[(int)LandmarkType::COUNT] = {
      // One room with its back wall, two corners and little else.
      /* RUINS */ {11, 8,
                   {{K::WALL_LONG, 0, 1}, {K::WALL_SHORT, 6, 1}, {K::PILLAR, 10, 1},
                    {K::STUMP, 0, 3}, {K::RUBBLE, 5, 3}, {K::PILLAR, 10, 4},
                    {K::STUMP, 0, 5}, {K::RUBBLE, 8, 6}, {K::WALL_SHORT, 0, 7},
                    {K::STUMP, 4, 7}, {K::PILLAR, 10, 7}}},
      /* STONE_CIRCLE */ {9, 7,
                          {{K::STONE_C, 4, 0}, {K::STONE_A, 1, 1}, {K::STONE_B, 7, 1},
                           {K::STONE_B, 0, 3}, {K::STONE_A, 8, 3}, {K::STONE_C, 1, 5},
                           {K::STONE_A, 7, 5}, {K::STONE_B, 4, 6}}},
      /* CAMP */ {6, 4, {{K::TENT, 0, 1}, {K::LOG, 0, 3}, {K::FIREPIT, 3, 3}}},
      /* SHACK */ {5, 3, {{K::SHACK, 0, 2}}},
  };
  return kLayouts[(int)t];
}

} // namespace

int Landmark::width() const { return layoutOf(type).w; }
int Landmark::height() const { return layoutOf(type).h; }
const std::vector<Piece> &Landmark::pieces() const { return layoutOf(type).pieces; }

bool Landmark::blocks(int tx, int ty) const {
  if (!contains(tx, ty))
    return false;
  for (const Piece &p : pieces()) {
    const Footprint f = footprintOf(p.kind);
    if (f.solid && tx >= x + p.dx && tx < x + p.dx + f.w && ty <= y + p.dy &&
        ty > y + p.dy - f.h)
      return true;
  }
  return false;
}

namespace landmarks {
namespace {

// Dry land that is not beach, under the whole of it and a tile round it. Nobody
// camped or built on bare mountain, so the small ones stay off that too.
bool groundSuits(const Island &island, const Landmark &l) {
  for (int ty = l.y - 1; ty <= l.y + l.height(); ++ty)
    for (int tx = l.x - 1; tx <= l.x + l.width(); ++tx) {
      const Biome b = island.sample(tx, ty).biome;
      if (isWater(b) || b == Biome::BEACH || (b == Biome::MOUNTAIN && !isLarge(l.type)))
        return false;
    }
  return true;
}

LandmarkType pickLarge(std::mt19937 &gen) {
  return rng::range(gen, 0, 1) ? LandmarkType::RUINS : LandmarkType::STONE_CIRCLE;
}
LandmarkType pick(std::mt19937 &gen) {
  if (rng::range(gen, 1, 100) > kSmallShare)
    return pickLarge(gen);
  return rng::range(gen, 0, 1) ? LandmarkType::CAMP : LandmarkType::SHACK;
}

Landmark centredOn(LandmarkType type, int cx, int cy) {
  Landmark l{type, 0, 0};
  l.x = cx - l.width() / 2;
  l.y = cy - l.height() / 2;
  return l;
}

} // namespace

int gapBetween(const Landmark &l, const Entrance &e) {
  const Footprint f = footprintOf(e.type);
  const int dx = std::max({l.x - (e.x + f.w), e.x - (l.x + l.width()), 0});
  const int dy = std::max({l.y - (e.y + f.h), e.y - (l.y + l.height()), 0});
  return std::max(dx, dy);
}

std::vector<Landmark> place(const Island &island, const std::vector<Entrance> &entrances) {
  std::mt19937 gen = rng::make(island.seed(), rng::Stream::LANDMARKS);
  std::vector<Landmark> out;

  // Half of the entrances, at random; an odd one out is a coin toss.
  const int n = (int)entrances.size();
  std::vector<int> order(n);
  for (int i = 0; i < n; ++i)
    order[i] = i;
  for (int i = n; i > 1; --i)
    std::swap(order[i - 1], order[gen() % i]);
  order.resize(n / 2 + (n % 2 ? rng::range(gen, 0, 1) : 0));

  // One by each of those. If nothing in the ring fits after a few hundred
  // throws, a small one gives way to a large one (an entrance among mountains),
  // and after that the ring widens (one hemmed in by water).
  for (int i : order) {
    const Entrance &e = entrances[i];
    bool placed = false;
    LandmarkType type = pick(gen);
    for (int reach = kFarGap; !placed && reach <= 4 * kFarGap;) {
      for (int t = 0; t < 400 && !placed; ++t) {
        const float angle = rng::range(gen, 0, 3599) / 3600.0f * 6.2831853f;
        const float far = (float)rng::range(gen, kNearGap, reach + 8);
        Landmark l = centredOn(type, (int)(e.centreX() + far * std::cos(angle)),
                               (int)(e.centreY() + far * std::sin(angle)));
        const int gap = gapBetween(l, e);
        if (gap < kNearGap || gap > reach || !groundSuits(island, l))
          continue;
        l.entrance = i;
        out.push_back(l);
        placed = true;
      }
      if (isLarge(type))
        reach *= 2;
      else
        type = pickLarge(gen);
    }
    if (!placed)
      debuglog::log("LANDMARK", "no ground near the %s at (%d, %d)",
                    entranceId(e.type), e.x, e.y);
  }

  // And as many with nothing by them.
  const IslandMap &map = island.map();
  const int k = IslandConfig::kCoarse;
  std::vector<int> cells;
  for (int c = 0; c < map.n * map.n; ++c)
    if (map.oceanDist[c] > 2.0f && map.lake[c] < 0)
      cells.push_back(c);
  for (size_t i = cells.size(); i > 1; --i)
    std::swap(cells[i - 1], cells[gen() % i]);
  for (size_t i = 0; i < order.size(); ++i) {
    const LandmarkType type = pick(gen);
    bool placed = false;
    for (int spacing = kEmptySpacing; !placed && spacing >= 50; spacing -= 50)
      for (int c : cells) {
        const int x = (c % map.n) * k + k / 2, y = (c / map.n) * k + k / 2;
        auto near = [&](float ox, float oy) { return std::hypot(ox - x, oy - y) < spacing; };
        if (std::hypot(island.spawnX() - x, island.spawnY() - y) < kSpawnGap)
          continue;
        if (std::any_of(entrances.begin(), entrances.end(),
                        [&](const Entrance &e) { return near(e.centreX(), e.centreY()); }) ||
            std::any_of(out.begin(), out.end(), [&](const Landmark &l) {
              return near((float)l.centreX(), (float)l.centreY());
            }))
          continue;
        const Landmark l = centredOn(type, x, y);
        if (!groundSuits(island, l))
          continue;
        out.push_back(l);
        placed = true;
        break;
      }
  }
  return out;
}

} // namespace landmarks
