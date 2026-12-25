#pragma once

#include "world/maze.hpp"
#include <deque>
#include <utility>
#include <vector>

// ============================================================================
// FlowField — every cell's walking distance to one target
// ============================================================================
// One breadth-first search outwards from the player labels each open cell with
// how many steps away he is. A mob then needs no search of its own: it steps
// to whichever neighbour has the smaller number, which is a shortest path. A
// hundred mobs cost the same one search as a single mob does, where A* would
// be run once for each.
//
// All steps cost the same, so plain BFS gives what Dijkstra would. Furniture
// blocks; a door is simply where a room cell and a corridor cell touch, so
// paths run through doors and the walker works out that it has to open one.
//
// O(cells within `reach`). Rebuild when the target changes cell.
// ============================================================================
class FlowField {
public:
  static constexpr int kFar = -1; // out of reach, or no way through

  void build(const Maze &maze, int tx, int ty, int reach) {
    m_steps.assign(maze.getWidth() * maze.getHeight(), kFar);
    std::deque<std::pair<int, int>> open;
    m_steps[maze.getIndex(tx, ty)] = 0;
    open.push_back({maze.wrapX(tx), maze.wrapY(ty)});
    while (!open.empty()) {
      const auto [x, y] = open.front();
      open.pop_front();
      const int d = m_steps[maze.getIndex(x, y)];
      if (d >= reach)
        continue;
      constexpr int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
      for (int i = 0; i < 4; ++i) {
        const int nx = maze.wrapX(x + dx[i]), ny = maze.wrapY(y + dy[i]);
        int &steps = m_steps[maze.getIndex(nx, ny)];
        if (steps != kFar || maze.isSolid(nx, ny))
          continue;
        steps = d + 1;
        open.push_back({nx, ny});
      }
    }
  }

  int at(const Maze &maze, int x, int y) const {
    return m_steps.empty() ? kFar : m_steps[maze.getIndex(x, y)];
  }

private:
  std::vector<int> m_steps; // indexed like the maze's own layers
};
