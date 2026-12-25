#include "world/item_spawner.hpp"
#include "core/rng.hpp"
#include <algorithm>

// ============================================================================
// Constructor
// ============================================================================
ItemSpawner::ItemSpawner(std::mt19937 &rng) : m_rng(rng) {}

// ============================================================================
// isNearCorridor — Cardinal Doorway Proximity Check
// ============================================================================
// Returns true if any of the 4 cardinal neighbours (N, E, S, W) of (x, y)
// is a corridor cell. Items should never be placed on these cells because
// they act as doorway transitions between rooms and corridors — placing
// an item here would block the entrance.
//
// Note: This was originally an 8-direction check (including diagonals),
// but diagonal corridors adjacent to rooms are structurally impossible
// in our maze — the generators enforce a no-diagonal-leak invariant
// via hasDiagonalLeak() at every carve step. A corridor can only appear
// diagonally to a room if it's also reachable cardinally, making the
// diagonal checks redundant.
//
// Time Complexity: O(1) — always exactly 4 neighbour checks.
// ============================================================================
bool ItemSpawner::isNearCorridor(const Maze &maze, int x, int y) const {
  return maze.getCell(x, y - 1) == Maze::CELL_CORRIDOR || // North
         maze.getCell(x + 1, y) == Maze::CELL_CORRIDOR || // East
         maze.getCell(x, y + 1) == Maze::CELL_CORRIDOR || // South
         maze.getCell(x - 1, y) == Maze::CELL_CORRIDOR;   // West
}

// ============================================================================
// isRoomCorner — Corner Proximity Check
// ============================================================================
// Returns true if the cell has walls adjacent to it on two adjacent sides
// (e.g. Left + Top, Right + Top, Left + Bottom, Right + Bottom).
// ============================================================================
bool ItemSpawner::isRoomCorner(const Maze &maze, int x, int y) const {
  bool leftWall = maze.getCell(x - 1, y) == Maze::CELL_WALL;
  bool rightWall = maze.getCell(x + 1, y) == Maze::CELL_WALL;
  bool topWall = maze.getCell(x, y - 1) == Maze::CELL_WALL;
  bool bottomWall = maze.getCell(x, y + 1) == Maze::CELL_WALL;

  return (leftWall && topWall) || (rightWall && topWall) ||
         (leftWall && bottomWall) || (rightWall && bottomWall);
}

// ============================================================================
// spawnBarrels — Place Barrels with Placement Rules
// ============================================================================
// Placement rules for radiation barrels:
//   1. Cell must be CELL_ROOM (barrels only appear inside rooms).
//   2. Cell must NOT be adjacent to a CELL_CORRIDOR in any cardinal
//      direction (avoids blocking doorways).
//   3. Cell must currently hold no item (ItemType::NONE).
//
// The method picks random cells within the given bounding box and retries
// up to maxAttempts times per barrel. This is a rejection sampling approach
// — simple, correct, and fast given the density of room cells.
//
// Alternative considered: Pre-collecting all valid cells into a list and
// sampling from it. This would guarantee O(1) placement but costs O(W*H)
// upfront. Rejection sampling is typically faster when valid cells are
// plentiful (which they are in our maze).
// ============================================================================
void ItemSpawner::spawnBarrels(Maze &maze, int count, int boundsX, int boundsY,
                               int boundsW, int boundsH) {
  // Distributions for random cell selection within the bounding box
  std::uniform_int_distribution<int> distX(boundsX, boundsX + boundsW - 1);
  std::uniform_int_distribution<int> distY(boundsY, boundsY + boundsH - 1);

  const int maxAttempts = 100; // Safety cap to avoid infinite loops

  for (int i = 0; i < count; ++i) {
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
      int x = distX(m_rng);
      int y = distY(m_rng);

      // Rule 1: Must be a room cell
      if (maze.getCell(x, y) != Maze::CELL_ROOM)
        continue;

      // Rule 2: Must not be adjacent to a corridor (doorway check)
      if (isNearCorridor(maze, x, y))
        continue;

      // Rule 3: Must not already contain an item
      if (maze.getItem(x, y) != ItemType::NONE)
        continue;

      // All rules passed — place the barrel
      maze.setItem(x, y, ItemType::TOXIC_WASTE);
      break;
    }
  }
}

// ============================================================================
// spawnMushroomClump — Spreads a clump of mushrooms from a starting cell
// ============================================================================
int ItemSpawner::spawnMushroomClump(Maze &maze, int startX, int startY,
                                    ItemType type) {
  std::uniform_int_distribution<int> sizeDist(2, 5);
  int targetSize = sizeDist(m_rng);
  int placed = 0;

  // We use a candidate list to organically grow the clump
  std::vector<std::pair<int, int>> candidates;
  candidates.push_back({startX, startY});

  while (placed < targetSize && !candidates.empty()) {
    // Pick a random candidate from the list
    std::uniform_int_distribution<int> candDist(0, candidates.size() - 1);
    int idx = candDist(m_rng);
    auto [cx, cy] = candidates[idx];

    // Remove the chosen candidate by swapping it with the last element
    candidates[idx] = candidates.back();
    candidates.pop_back();

    // Verify it is still valid: must be a radiated room cell with no item,
    // and must not be right in front of a door (corridor).
    bool isValidRad = (type == ItemType::MAGIC_MUSHROOM)
                          ? (maze.getRadiationLevel(cx, cy) > 0)
                          : (maze.getRadiationLevel(cx, cy) == 0);
    if (maze.getCell(cx, cy) == Maze::CELL_ROOM &&
        maze.getItem(cx, cy) == ItemType::NONE && isValidRad &&
        !isNearCorridor(maze, cx, cy)) {

      // Place the mushroom
      maze.setItem(cx, cy, type);
      placed++;

      // Add neighbors to candidates list
      const int dx[] = {1, -1, 0, 0};
      const int dy[] = {0, 0, 1, -1};
      for (int i = 0; i < 4; ++i) {
        candidates.push_back({maze.wrapX(cx + dx[i]), maze.wrapY(cy + dy[i])});
      }
    }
  }
  return placed;
}

// ============================================================================
// spawnMushrooms — Places mushroom clumps in room corners
// ============================================================================
void ItemSpawner::spawnMushrooms(Maze &maze, ItemType type, int target,
                                 int boundsX, int boundsY, int boundsW,
                                 int boundsH) {
  if (boundsW == -1)
    boundsW = maze.getWidth();
  if (boundsH == -1)
    boundsH = maze.getHeight();

  std::uniform_real_distribution<float> chance(0.0f, 1.0f);
  int totalPlaced = 0;

  // If we have a target count (e.g. respawning), we randomly pick corners
  // inside the bounds and try to spawn clumps until we reach the target.
  if (target > 0) {
    // Collect all valid corners in the zone
    std::vector<std::pair<int, int>> validCorners;
    for (int y = boundsY; y < boundsY + boundsH; ++y) {
      for (int x = boundsX; x < boundsX + boundsW; ++x) {
        bool isValidRad = (type == ItemType::MAGIC_MUSHROOM)
                              ? (maze.getRadiationLevel(x, y) > 0)
                              : (maze.getRadiationLevel(x, y) == 0);
        if (maze.getCell(x, y) == Maze::CELL_ROOM &&
            maze.getItem(x, y) == ItemType::NONE && isValidRad &&
            isRoomCorner(maze, x, y) && !isNearCorridor(maze, x, y)) {
          validCorners.push_back({x, y});
        }
      }
    }

    if (validCorners.empty())
      return;

    std::uniform_int_distribution<int> cornerDist(0, validCorners.size() - 1);
    int attempts = 0;
    while (totalPlaced < target && attempts < 100) { // Safety break
      auto [cx, cy] = validCorners[cornerDist(m_rng)];
      if (maze.getItem(cx, cy) == ItemType::NONE) {
        totalPlaced += spawnMushroomClump(maze, cx, cy, type);
      }
      attempts++;
    }
  }
  // Initial generation: scan all bounds and apply 3% chance to each corner
  else {
    for (int y = boundsY; y < boundsY + boundsH; ++y) {
      for (int x = boundsX; x < boundsX + boundsW; ++x) {
        bool isValidRad = (type == ItemType::MAGIC_MUSHROOM)
                              ? (maze.getRadiationLevel(x, y) > 0)
                              : (maze.getRadiationLevel(x, y) == 0);
        if (maze.getCell(x, y) == Maze::CELL_ROOM &&
            maze.getItem(x, y) == ItemType::NONE && isValidRad &&
            isRoomCorner(maze, x, y) && !isNearCorridor(maze, x, y)) {

          if (chance(m_rng) < 0.04f) {
            totalPlaced += spawnMushroomClump(maze, x, y, type);
          }
        }
      }
    }
  }
}

// ============================================================================
// spawnCupboards — Place Cupboards Against Room Walls
// ============================================================================
// Cupboards are wall-hugging furniture that lean against a wall on one side.
// They introduce context-dependent rendering: the texture drawn depends on
// which direction the adjacent wall is (above, left, or right).
//
// Placement rules:
//   1. Cell must be CELL_ROOM.
//   2. At least one of {Up, Left, Right} neighbours must be CELL_WALL.
//   3. The cell directly BELOW must NOT be CELL_WALL (no south-wall spawns).
//   4. No CELL_CORRIDOR in any of the 4 cardinal neighbours (doorway check).
//   5. Cell must currently hold no item (ItemType::NONE).
//
// Time Complexity: O(W*H) scan of the bounding box. Each cell check is O(1).
//
// Alternative considered: Rejection sampling (like barrels). Rejected because
// wall-adjacent room cells are rarer than general room cells, making the
// rejection rate too high. A full scan with probability filtering is more
// reliable here.
// ============================================================================
void ItemSpawner::spawnCupboards(Maze &maze, int target, int boundsX,
                                 int boundsY, int boundsW, int boundsH) {
  if (boundsW == -1)
    boundsW = maze.getWidth();
  if (boundsH == -1)
    boundsH = maze.getHeight();

  std::uniform_real_distribution<float> chance(0.0f, 1.0f);
  int totalPlaced = 0;

  // Lambda encapsulating all 5 placement rules for a single cell.
  // Returns true if (x, y) is a valid cupboard location.
  auto isValidCupboardCell = [&](int x, int y) -> bool {
    // Rule 1: Must be a room cell
    if (maze.getCell(x, y) != Maze::CELL_ROOM)
      return false;

    // Rule 5: Must not already contain an item
    if (maze.getItem(x, y) != ItemType::NONE)
      return false;

    // Rule 4: Must not be adjacent to a corridor in any cardinal direction
    // (doorway exclusion — furniture would block passage)
    if (isNearCorridor(maze, x, y))
      return false;

    // Rule 3: Cell directly below must NOT be a wall
    if (maze.getCell(x, y + 1) == Maze::CELL_WALL)
      return false;

    // Rule 2: At least one wall in Up, Left, or Right direction
    bool wallAbove = maze.getCell(x, y - 1) == Maze::CELL_WALL;
    bool wallLeft = maze.getCell(x - 1, y) == Maze::CELL_WALL;
    bool wallRight = maze.getCell(x + 1, y) == Maze::CELL_WALL;

    if (!wallAbove && !wallLeft && !wallRight) {
      return false;
    }

    // Rule 6: No items directly one tile in front of where it is facing
    int frontX = x;
    int frontY = y;
    if (wallAbove) {
      frontY = y + 1; // Faces down
    } else if (wallRight) {
      frontX = x - 1; // Faces left
    } else if (wallLeft) {
      frontX = x + 1; // Faces right
    }

    if (maze.getItem(frontX, frontY) != ItemType::NONE) {
      return false;
    }

    return true;
  };

  auto initCupboard = [&](int cx, int cy) {
    auto &inv = maze.getCupboardInventory(cx, cy);
    inv.fill(InventorySlot{ItemType::NONE, 0});

    auto getEmptySlot = [&]() -> int {
      std::vector<int> emptySlots;
      for (int i = 0; i < (int)inv.size(); ++i) {
        if (inv[i].type == ItemType::NONE)
          emptySlots.push_back(i);
      }
      if (emptySlots.empty())
        return -1;
      std::uniform_int_distribution<int> dist(0, emptySlots.size() - 1);
      return emptySlots[dist(m_rng)];
    };

    if (chance(m_rng) < 0.5f) {
      int slot = getEmptySlot();
      if (slot != -1) {
        std::uniform_int_distribution<int> countDist(1, 2);
        inv[slot].type = ItemType::PAPER;
        inv[slot].count = countDist(m_rng);
      }
    }

    if (chance(m_rng) < 0.35f) {
      int slot = getEmptySlot();
      if (slot != -1) {
        inv[slot].type = ItemType::PENCIL;
        inv[slot].count = 1;
      }
    }
  };

  // --- Target-based spawning (zone regeneration) ---
  if (target > 0) {
    // Collect all valid cells, then randomly pick from them
    std::vector<std::pair<int, int>> validCells;
    for (int y = boundsY; y < boundsY + boundsH; ++y) {
      for (int x = boundsX; x < boundsX + boundsW; ++x) {
        if (isValidCupboardCell(x, y)) {
          validCells.push_back({x, y});
        }
      }
    }

    if (validCells.empty())
      return;

    std::uniform_int_distribution<int> cellDist(0, validCells.size() - 1);
    int attempts = 0;
    while (totalPlaced < target && attempts < 200) {
      auto [cx, cy] = validCells[cellDist(m_rng)];
      if (maze.getItem(cx, cy) == ItemType::NONE) {
        maze.setItem(cx, cy, ItemType::CUPBOARD);
        initCupboard(cx, cy);
        totalPlaced++;
      }
      attempts++;
    }
  }
  // --- Initial generation: scan and apply 3% chance ---
  else {
    for (int y = boundsY; y < boundsY + boundsH; ++y) {
      for (int x = boundsX; x < boundsX + boundsW; ++x) {
        if (isValidCupboardCell(x, y) && chance(m_rng) < 0.03f) {
          maze.setItem(x, y, ItemType::CUPBOARD);
          initCupboard(x, y);
          totalPlaced++;
        }
      }
    }
  }
}

// ============================================================================
// spawnTables — Place Tables
// ============================================================================
void ItemSpawner::spawnTables(Maze &maze, int target, int boundsX, int boundsY,
                              int boundsW, int boundsH) {
  if (boundsW == -1)
    boundsW = maze.getWidth();
  if (boundsH == -1)
    boundsH = maze.getHeight();

  std::uniform_real_distribution<float> chance(0.0f, 1.0f);
  int totalPlaced = 0;

  auto isValidTablePair = [&](int x1, int y1, int x2, int y2) -> bool {
    if (x1 < 0 || x1 >= maze.getWidth() || y1 < 0 || y1 >= maze.getHeight())
      return false;
    if (x2 < 0 || x2 >= maze.getWidth() || y2 < 0 || y2 >= maze.getHeight())
      return false;
    if (maze.getCell(x1, y1) != Maze::CELL_ROOM ||
        maze.getCell(x2, y2) != Maze::CELL_ROOM)
      return false;
    if (isNearCorridor(maze, x1, y1) || isNearCorridor(maze, x2, y2))
      return false;

    // Check for any items within 1-cell radius
    int minX = std::min(x1, x2);
    int maxX = std::max(x1, x2);
    int minY = std::min(y1, y2);
    int maxY = std::max(y1, y2);
    for (int ny = minY - 1; ny <= maxY + 1; ++ny) {
      for (int nx = minX - 1; nx <= maxX + 1; ++nx) {
        if (nx >= 0 && nx < maze.getWidth() && ny >= 0 &&
            ny < maze.getHeight()) {
          if (maze.getItem(nx, ny) != ItemType::NONE)
            return false;
        }
      }
    }

    return true;
  };

  if (target > 0) {
    std::vector<std::pair<int, int>> validHorizontal;
    std::vector<std::pair<int, int>> validVertical;
    for (int y = boundsY; y < boundsY + boundsH; ++y) {
      for (int x = boundsX; x < boundsX + boundsW; ++x) {
        if (isValidTablePair(x, y, x + 1, y))
          validHorizontal.push_back({x, y});
        if (isValidTablePair(x, y, x, y + 1))
          validVertical.push_back({x, y});
      }
    }

    if (validHorizontal.empty() && validVertical.empty())
      return;

    int attempts = 0;
    while (totalPlaced < target && attempts < 200) {
      bool pickHorizontal = !validHorizontal.empty() &&
                            (validVertical.empty() || chance(m_rng) < 0.5f);

      if (pickHorizontal) {
        std::uniform_int_distribution<int> dist(0, validHorizontal.size() - 1);
        auto [cx, cy] = validHorizontal[dist(m_rng)];
        if (isValidTablePair(cx, cy, cx + 1, cy)) {
          maze.setItem(cx, cy, ItemType::TABLE);
          maze.setItemState(cx, cy, 0); // Horizontal Left
          maze.setItem(cx + 1, cy, ItemType::TABLE);
          maze.setItemState(cx + 1, cy, 1); // Horizontal Right (Root)
          totalPlaced++;
        }
      } else {
        std::uniform_int_distribution<int> dist(0, validVertical.size() - 1);
        auto [cx, cy] = validVertical[dist(m_rng)];
        if (isValidTablePair(cx, cy, cx, cy + 1)) {
          maze.setItem(cx, cy, ItemType::TABLE);
          maze.setItemState(cx, cy, 2); // Vertical Top
          maze.setItem(cx, cy + 1, ItemType::TABLE);
          maze.setItemState(cx, cy + 1, 3); // Vertical Bottom (Root)
          totalPlaced++;
        }
      }
      attempts++;
    }
  } else {
    for (int y = boundsY; y < boundsY + boundsH; ++y) {
      for (int x = boundsX; x < boundsX + boundsW; ++x) {
        bool tryHorizontalFirst = chance(m_rng) < 0.5f;
        bool placed = false;

        if (tryHorizontalFirst) {
          if (isValidTablePair(x, y, x + 1, y) && chance(m_rng) < 0.007f) {
            maze.setItem(x, y, ItemType::TABLE);
            maze.setItemState(x, y, 0);
            maze.setItem(x + 1, y, ItemType::TABLE);
            maze.setItemState(x + 1, y, 1);
            placed = true;
          } else if (!placed && isValidTablePair(x, y, x, y + 1) &&
                     chance(m_rng) < 0.007f) {
            maze.setItem(x, y, ItemType::TABLE);
            maze.setItemState(x, y, 2);
            maze.setItem(x, y + 1, ItemType::TABLE);
            maze.setItemState(x, y + 1, 3);
            placed = true;
          }
        } else {
          if (isValidTablePair(x, y, x, y + 1) && chance(m_rng) < 0.007f) {
            maze.setItem(x, y, ItemType::TABLE);
            maze.setItemState(x, y, 2);
            maze.setItem(x, y + 1, ItemType::TABLE);
            maze.setItemState(x, y + 1, 3);
            placed = true;
          } else if (!placed && isValidTablePair(x, y, x + 1, y) &&
                     chance(m_rng) < 0.007f) {
            maze.setItem(x, y, ItemType::TABLE);
            maze.setItemState(x, y, 0);
            maze.setItem(x + 1, y, ItemType::TABLE);
            maze.setItemState(x + 1, y, 1);
            placed = true;
          }
        }
        if (placed) {
          totalPlaced++;
        }
      }
    }
  }
}

// ============================================================================
// spawnMagicBookOfMaps — Place the magic book on the closest table
// ============================================================================
ItemSpawner::BookSpawnResult
ItemSpawner::spawnMagicBookOfMaps(Maze &maze, int originX, int originY) {
  std::vector<std::pair<int, int>> validTables;

  for (int y = 0; y < maze.getHeight(); ++y) {
    for (int x = 0; x < maze.getWidth(); ++x) {
      if (maze.getItem(x, y) == ItemType::TABLE) {
        int state = maze.getItemState(x, y);
        // Only consider the root blocks of the table to avoid spawning on both
        // halves
        if (state == 1 || state == 3) {
          float dx = (float)(x - originX);
          float dy = (float)(y - originY);
          float dist = std::sqrt(dx * dx + dy * dy);
          if (dist <= 20.0f) {
            validTables.push_back({x, y});
          }
        }
      }
    }
  }

  if (validTables.empty()) {
    return BookSpawnResult::NO_TABLE_IN_RANGE;
  }

  std::uniform_int_distribution<int> pick(0, (int)validTables.size() - 1);
  auto [bestX, bestY] = validTables[pick(m_rng)];
  maze.spawnMagicBook(bestX, bestY);
  return BookSpawnResult::SPAWNED;
}

// ============================================================================
// spawnInitialItems — One-Shot World Population
// ============================================================================
// Called once after maze generation. Determines item counts internally
// using the shared RNG, then delegates to per-item-type spawn methods.
//
// This keeps Application completely decoupled from item spawn logic —
// it just calls spawnInitialItems() and the spawner handles everything.
// ============================================================================
void ItemSpawner::spawnInitialItems(Maze &maze) {
  // Barrel count: uniformly random from [3, 5]
  std::uniform_int_distribution<int> barrelCountDist(3, 5);
  int barrelCount = barrelCountDist(m_rng);

  // Spawn barrels across the entire maze
  spawnBarrels(maze, barrelCount, 0, 0, maze.getWidth(), maze.getHeight());

  // Trigger radiation zone calculation now that barrels are placed
  maze.calculateRadiationZones();

  // Mushrooms require radiation info
  spawnMushrooms(maze, ItemType::MAGIC_MUSHROOM);
  spawnMushrooms(maze, ItemType::MUSHROOM);

  // Phase 3: Furniture spawning — cupboards lean against room walls
  spawnCupboards(maze);

  // Tables
  spawnTables(maze);
}

// ============================================================================
// respawnItems — Zone Regeneration Replenishment
// ============================================================================
// After a shifting zone regenerates, this method replaces the items that
// were destroyed. The itemsToSpawn map (from Maze::clearItemsInZone)
// tells us exactly what types and counts to replenish.
//
// Items are spawned only within the zone boundaries to ensure they land
// in the freshly carved rooms.
// ============================================================================
void ItemSpawner::respawnItems(Maze &maze,
                               const std::map<ItemType, int> &itemsToSpawn,
                               int zoneX, int zoneY, int zoneW, int zoneH) {
  // First, spawn barrels to establish radiation zones
  auto itBarrel = itemsToSpawn.find(ItemType::TOXIC_WASTE);
  if (itBarrel != itemsToSpawn.end()) {
    spawnBarrels(maze, itBarrel->second, zoneX, zoneY, zoneW, zoneH);
  }

  // Recalculate radiation zones before spawning mushrooms
  maze.calculateRadiationZones();

  // Then spawn other items
  for (const auto &[type, count] : itemsToSpawn) {
    if (type == ItemType::TOXIC_WASTE)
      continue;

    switch (type) {
    case ItemType::MUSHROOM:
      spawnMushrooms(maze, ItemType::MUSHROOM, count, zoneX, zoneY, zoneW,
                     zoneH);
      break;
    case ItemType::MAGIC_MUSHROOM:
      spawnMushrooms(maze, ItemType::MAGIC_MUSHROOM, count, zoneX, zoneY, zoneW,
                     zoneH);
      break;
    case ItemType::CUPBOARD:
      spawnCupboards(maze, count, zoneX, zoneY, zoneW, zoneH);
      break;
    case ItemType::TABLE:
      spawnTables(maze, count / 2, zoneX, zoneY, zoneW, zoneH);
      break;
    default:
      break;
    }
  }
}

// ============================================================================
// hideScrewdrivers - a rare find, spread over the maze's cupboards
// ============================================================================
void ItemSpawner::hideScrewdrivers(Maze &maze, int count,
                                   const std::vector<Maze::Room> &zones) {
  std::vector<std::pair<int, int>> cupboards;
  for (int y = 0; y < maze.getHeight(); ++y)
    for (int x = 0; x < maze.getWidth(); ++x) {
      // One cell of margin: clearItemsInZone clears that far past a strip.
      const bool shifts = std::any_of(zones.begin(), zones.end(), [&](const Maze::Room &z) {
        return x >= z.x - 1 && x <= z.x + z.width && y >= z.y - 1 && y <= z.y + z.height;
      });
      if (!shifts && maze.getItem(x, y) == ItemType::CUPBOARD)
        cupboards.push_back({x, y});
    }
  for (int i = 0; i < count && !cupboards.empty(); ++i) {
    const int pick = rng::range(m_rng, 0, (int)cupboards.size() - 1);
    const auto [x, y] = cupboards[pick];
    cupboards.erase(cupboards.begin() + pick);
    for (InventorySlot &slot : maze.getCupboardInventory(x, y)) {
      if (slot.type == ItemType::NONE) {
        slot = {ItemType::SCREWDRIVER, 1};
        break;
      }
    }
  }
}
