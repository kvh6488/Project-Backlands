#include "entities/body.hpp"
#include <algorithm>
#include <cmath>

void Body::move(const World &world, Vector2 delta) {
  pos.x += delta.x;
  pushOut(world);
  pos.y += delta.y;
  pushOut(world);
}

void Body::pushOut(const World &world) {
  const Maze *maze = world.asMaze();
  const int cellSize = world.getCellSize();
  const int startX = world.toGridX(pos.x - radius), endX = world.toGridX(pos.x + radius);
  const int startY = world.toGridY(pos.y - radius), endY = world.toGridY(pos.y + radius);

  for (int y = startY; y <= endY; ++y) {
    for (int x = startX; x <= endX; ++x) {
      // Walls, props and placed items, plus - in the maze - whichever side of
      // the room/corridor seal this body is not on.
      const bool solid = flies && maze ? maze->getCell(x, y) == Maze::CELL_WALL
                                       : world.isSolid(x, y);
      if (!solid && !(maze && maze->isSealedFrom(x, y, area)))
        continue;

      Rectangle box = {(float)(x * cellSize), (float)(y * cellSize),
                       (float)cellSize, (float)cellSize};
      // A cupboard is shallower than its cell, so one can stand close to its
      // front - whichever side faces away from the wall it is on.
      if (maze && maze->getItem(x, y) == ItemType::CUPBOARD) {
        const float shrink = 14.0f;
        if (maze->getCell(x, y - 1) == Maze::CELL_WALL) {
          box.height -= shrink;
        } else if (maze->getCell(x + 1, y) == Maze::CELL_WALL) {
          box.x += shrink;
          box.width -= shrink;
        } else if (maze->getCell(x - 1, y) == Maze::CELL_WALL) {
          box.width -= shrink;
        }
      }

      const float dx = pos.x - std::clamp(pos.x, box.x, box.x + box.width);
      const float dy = pos.y - std::clamp(pos.y, box.y, box.y + box.height);
      const float distSq = dx * dx + dy * dy;
      if (distSq > 0.0f && distSq < radius * radius) {
        const float dist = std::sqrt(distSq);
        pos.x += dx / dist * (radius - dist);
        pos.y += dy / dist * (radius - dist);
      } else if (distSq == 0.0f) {
        pos.y -= radius; // centre inside the box: no line to push along
      }
    }
  }
}
