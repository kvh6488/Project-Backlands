#include "world/underworld.hpp"
#include "core/debug_log.hpp"
#include "core/rng.hpp"
#include "world/generators/bsp_generator.hpp"
#include "world/generators/loop_generator.hpp"
#include "world/generators/prims_generator.hpp"
#include "world/generators/tunnel_borer.hpp"
#include "world/item_spawner.hpp"
#include <algorithm>
#include <map>

Underworld::Underworld(unsigned int seed)
    : m_seed(seed), m_maze(kWidth, kHeight, grid::CELL) {
  generate();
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
      buildTicTacToeZones(m_maze.getWidth(), m_maze.getHeight(), m_zoneThickness);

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
