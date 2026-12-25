#include "world/underworld.hpp"
#include "core/debug_log.hpp"
#include "core/rng.hpp"
#include "world/generators/bsp_generator.hpp"
#include "world/generators/loop_generator.hpp"
#include "world/generators/prims_generator.hpp"
#include "world/generators/tunnel_borer.hpp"
#include "world/item_spawner.hpp"
#include <algorithm>
#include <cstdlib>
#include <map>

Underworld::Underworld(unsigned int seed, const std::vector<LandingWish> &wishes)
    : m_seed(seed), m_maze(kWidth, kHeight, grid::CELL) {
  generate();
  for (const LandingWish &wish : wishes)
    placeLanding(wish);
  // Hidden only where no shift can take them, so a run never loses one.
  std::mt19937 gen = rng::make(m_seed, rng::Stream::SCREWDRIVERS);
  ItemSpawner(gen).hideScrewdrivers(
      m_maze, kScrewdrivers, buildTicTacToeZones(kWidth, kHeight, kZoneThickness));
}

// ============================================================================
// placeLanding - the room an entrance comes out in
// ============================================================================
// Rooms are tried nearest first (from the wished cell to the room's middle).
// One qualifies if it is clear of every shifting strip by a cell, unradiated,
// not already a landing, and has a stretch of top wall free for the fixture.
// O(R log R) for R rooms, once per entrance.
// ============================================================================
void Underworld::placeLanding(const LandingWish &wish) {
  const std::vector<Maze::Room> zones =
      buildTicTacToeZones(kWidth, kHeight, kZoneThickness);
  auto permanent = [&](const Maze::Room &r) {
    return std::none_of(zones.begin(), zones.end(), [&](const Maze::Room &z) {
      return r.x <= z.x + z.width + 1 && r.x + r.width >= z.x - 1 &&
             r.y <= z.y + z.height + 1 && r.y + r.height >= z.y - 1;
    });
  };
  auto holds = [](const Maze::Room &r, int x, int y) {
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
  };
  // Open floor that is not somebody's way through: no item, no door beside it.
  auto free = [&](int x, int y) {
    if (m_maze.getCell(x, y) != Maze::CELL_ROOM ||
        m_maze.getItem(x, y) != ItemType::NONE)
      return false;
    for (int d = 0; d < 4; ++d) {
      const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
      if (m_maze.getCell(x + dx[d], y + dy[d]) == Maze::CELL_CORRIDOR)
        return false;
    }
    return true;
  };

  std::vector<Maze::Room> rooms = m_maze.getRooms();
  auto far = [&](const Maze::Room &r) {
    const int dx = 2 * r.x + r.width - 2 * wish.cx, dy = 2 * r.y + r.height - 2 * wish.cy;
    return dx * dx + dy * dy;
  };
  std::stable_sort(rooms.begin(), rooms.end(), [&](const Maze::Room &a, const Maze::Room &b) {
    return far(a) < far(b);
  });

  const int half = wish.type == EntranceType::LIFT ? 1 : 0; // a lift is 3 wide
  for (const Maze::Room &r : rooms) {
    const int mx = r.x + r.width / 2, my = r.y + r.height / 2;
    if (!permanent(r) || m_maze.getRadiationLevel(mx, my) > 0 ||
        std::any_of(m_landings.begin(), m_landings.end(),
                    [&](const Landing &l) { return holds(r, l.x, l.y); }))
      continue;

    if (wish.type == EntranceType::SINKHOLE) {
      // Lands on open floor, as near the middle as the furniture allows.
      int x, y;
      if (!m_maze.findNearestEmptyItemCell(mx, my, 2, x, y) || !free(x, y) || !holds(r, x, y))
        continue;
      m_landings.push_back({x, y});
      return;
    }
    // Along the top wall, from the middle outwards.
    for (int i = 0; i < 2 * r.width; ++i) {
      const int x = mx + (i % 2 ? (i + 1) / 2 : -(i / 2)), y = r.y;
      // Wall on either side too, or it would stand out into a merged room.
      bool fits = m_maze.getCell(x - half - 1, y - 1) == Maze::CELL_WALL &&
                  m_maze.getCell(x + half + 1, y - 1) == Maze::CELL_WALL;
      for (int dx = -half; dx <= half && fits; ++dx)
        fits = holds(r, x + dx, y) && free(x + dx, y) && free(x + dx, y + 1) &&
               m_maze.getCell(x + dx, y - 1) == Maze::CELL_WALL &&
               m_maze.getCell(x + dx, y - 2) == Maze::CELL_WALL;
      if (!fits)
        continue;
      const ItemType fixture = wish.type == EntranceType::HATCH  ? ItemType::LADDER
                               : wish.type == EntranceType::VENT ? ItemType::VENT_DUCT
                                                                 : ItemType::LIFT_DOOR;
      const int exitY = fixture == ItemType::LADDER ? y - 1 : y;
      for (int dx = -half; dx <= half; ++dx)
        m_maze.setItem(x + dx, exitY, fixture);
      m_maze.setItemState(x, exitY, (int)m_landings.size() + 1);
      m_landings.push_back({x, exitY + 1, x, exitY});
      return;
    }
  }
  // Not seen in practice. Landing i must stay entrance i, so come out at the
  // spawn room rather than leave a gap.
  debuglog::log("MAZE", "no room for a %s near (%d, %d); using the spawn",
                entranceId(wish.type), wish.cx, wish.cy);
  m_landings.push_back({m_maze.toGridX(m_spawn.x), m_maze.toGridY(m_spawn.y)});
}

int Underworld::landingBeside(int x, int y) const {
  for (size_t i = 0; i < m_landings.size(); ++i) {
    const Landing &l = m_landings[i];
    if (l.exitX < 0)
      continue;
    // In front of any of a lift's three cells counts.
    const int half = m_maze.getItem(l.exitX, l.exitY) == ItemType::LIFT_DOOR ? 1 : 0;
    const int dx = std::abs(m_maze.wrapX(x) - l.exitX), dy = m_maze.wrapY(y) - l.exitY;
    if ((dy == 1 && dx <= half) || (dy == 0 && dx == half + 1))
      return (int)i;
  }
  return -1;
}

// Breadth-first from the cell, over floor and furniture alike, so cupboards
// turn up in walking order.
void Underworld::leaveBatNear(int x, int y) {
  constexpr size_t kLookAt = 4;
  struct Step {
    int x, y;
    bool outside; // has been through a door
  };
  std::vector<bool> seen(kWidth * kHeight, false);
  std::vector<Step> queue{{m_maze.wrapX(x), m_maze.wrapY(y), false}};
  seen[m_maze.getIndex(x, y)] = true;
  std::vector<std::pair<int, int>> found;
  for (size_t i = 0; i < queue.size() && found.size() < kLookAt; ++i) {
    const Step at = queue[i];
    if (at.outside && m_maze.getItem(at.x, at.y) == ItemType::CUPBOARD)
      found.push_back({at.x, at.y});
    constexpr int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
    for (int d = 0; d < 4; ++d) {
      const int nx = m_maze.wrapX(at.x + dx[d]), ny = m_maze.wrapY(at.y + dy[d]);
      const int cell = m_maze.getCell(nx, ny);
      if (cell == Maze::CELL_WALL || seen[m_maze.getIndex(nx, ny)])
        continue;
      seen[m_maze.getIndex(nx, ny)] = true;
      queue.push_back({nx, ny, at.outside || cell == Maze::CELL_CORRIDOR});
    }
  }
  for (const auto &[cx, cy] : found)
    for (const InventorySlot &slot : m_maze.getCupboardInventory(cx, cy))
      if (slot.type == ItemType::BAT)
        return;
  for (const auto &[cx, cy] : found)
    for (InventorySlot &slot : m_maze.getCupboardInventory(cx, cy))
      if (slot.type == ItemType::NONE) {
        slot = {ItemType::BAT, 1};
        debuglog::log("MAZE", "a bat in the cupboard at (%d, %d)", cx, cy);
        return;
      }
}

// The first layout and its items are one system with one stream, seeded with
// the run's seed as it is: that is what the named seeds in dev/debug_seeds.hpp
// (a mushroom room, a barrel room...) were chosen under.
void Underworld::generate() {
  debuglog::log("MAZE", "generating %dx%d world from seed %u",
                m_maze.getWidth(), m_maze.getHeight(), m_seed);
  std::mt19937 gen(m_seed);

  BSPGenerator bsp;
  bsp.generate(m_maze, gen);
  int midRoomIdx = bsp.getMiddleRoomIndex();

  PrimsGenerator prims;
  prims.generate(m_maze, gen, midRoomIdx);

  LoopGenerator loops;
  loops.generate(m_maze, gen);

  TunnelBorer borer;
  borer.ensureConnectivity(m_maze);

  prims.pruneSmallAlcoves(m_maze, 5);
  ItemSpawner(gen).spawnInitialItems(m_maze);

  if (!m_maze.getRooms().empty() && midRoomIdx >= 0) {
    const Maze::Room &room = m_maze.getRooms()[midRoomIdx];
    m_spawn = {(room.x + room.width / 2.0f) * m_maze.getCellSize(),
               (room.y + room.height / 2.0f) * m_maze.getCellSize()};
  }
}

// ============================================================================
// buildTicTacToeZones - the eight shifting strips, derived from maze size
// ============================================================================
// Two full-height vertical strips and two horizontal bands, the bands cut into
// three segments by the verticals - a noughts-and-crosses board. These used to
// be eight hardcoded rectangles that were only correct at 250x150.
//
// The strip positions are fractions of each dimension (22%/72% across, 20%/70%
// down), computed with integer arithmetic so they reproduce the original
// hand-tuned numbers exactly at 250x150 rather than drifting by a rounding
// error. The asymmetry is deliberate: it makes the centre band the largest, so
// the middle of the world shifts least.
// ============================================================================
std::vector<Maze::Room> Underworld::buildTicTacToeZones(int width, int height,
                                                          int thickness) {
  const int w = width;
  const int h = height;
  const int t = thickness;

  const int vx[2] = {w * 22 / 100, w * 72 / 100}; // 55, 180 at width 250
  const int hy[2] = {h * 20 / 100, h * 70 / 100}; // 30, 105 at height 150

  // Where each horizontal segment starts, and how wide it is: the gaps the
  // vertical strips leave behind.
  const int segX[3] = {0, vx[0] + t, vx[1] + t};
  const int segW[3] = {vx[0], vx[1] - (vx[0] + t), w - (vx[1] + t)};

  std::vector<Maze::Room> zones;
  zones.push_back({vx[0], 0, t, h});
  zones.push_back({vx[1], 0, t, h});

  for (int band = 0; band < 2; ++band) {
    for (int seg = 0; seg < 3; ++seg) {
      if (segW[seg] > 0) {
        zones.push_back({segX[seg], hy[band], segW[seg], t});
      }
    }
  }
  return zones;
}

void Underworld::shiftZones() {
  std::vector<Maze::Room> zones =
      buildTicTacToeZones(m_maze.getWidth(), m_maze.getHeight(), kZoneThickness);

  std::vector<std::map<ItemType, int>> removedPerZone(zones.size());
  for (size_t i = 0; i < zones.size(); ++i) {
    const auto &z = zones[i];
    int startX = std::max(0, z.x - 1);
    int startY = std::max(0, z.y - 1);
    int w = std::min(m_maze.getWidth() - startX, z.width + 2);
    int h = std::min(m_maze.getHeight() - startY, z.height + 2);
    removedPerZone[i] = m_maze.clearItemsInZone(startX, startY, w, h);
  }

  m_maze.clearShiftingZones();
  for (const auto &z : zones) {
    m_maze.addShiftingZone(z.x, z.y, z.width, z.height);
    m_maze.eraseZone(z.x, z.y, z.width, z.height);
  }

  ++m_shiftCount;
  std::mt19937 shiftRng =
      rng::make(m_seed, rng::Stream::MAZE_SHIFT, (uint32_t)m_shiftCount);
  BSPGenerator bsp;
  PrimsGenerator prims;
  LoopGenerator loops;

  for (const auto &z : zones) {
    bsp.generateZone(m_maze, shiftRng, z.x, z.y, z.width, z.height);
  }
  for (const auto &z : zones) {
    prims.generateZone(m_maze, shiftRng, z.x, z.y, z.width, z.height);
  }
  for (const auto &z : zones) {
    loops.generateZone(m_maze, shiftRng, z.x, z.y, z.width, z.height);
  }

  TunnelBorer borer;
  borer.ensureConnectivity(m_maze);
  prims.pruneSmallAlcoves(m_maze, 5);

  ItemSpawner spawner(shiftRng);
  for (size_t i = 0; i < zones.size(); ++i) {
    const auto &z = zones[i];
    int startX = std::max(0, z.x - 1);
    int startY = std::max(0, z.y - 1);
    int w = std::min(m_maze.getWidth() - startX, z.width + 2);
    int h = std::min(m_maze.getHeight() - startY, z.height + 2);
    spawner.respawnItems(m_maze, removedPerZone[i], startX, startY, w, h);
  }

  m_maze.calculateRadiationZones();
}
