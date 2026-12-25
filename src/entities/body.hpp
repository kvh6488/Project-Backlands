#pragma once

#include "world/maze.hpp"
#include "world/world.hpp"
#include <raylib.h>

// ============================================================================
// Body — something round that walks about and does not pass through walls
// ============================================================================
// The part the player, mobs and animals share: a circle, which side of the
// maze's room/corridor seal it is on, and how it slides along what it hits.
//
// COLLISION is circle against box. For each solid cell the circle touches,
// find the nearest point of the box to the centre and push straight out along
// that line. Moving one axis at a time is what makes a body slide along a wall
// instead of sticking to it. O(cells touched), about 4 a move.
// ============================================================================
struct Body {
  Vector2 pos{0.0f, 0.0f}; // centre, world pixels
  float radius = 10.0f;
  AreaState area = AreaState::ROOM;
  bool flies = false; // over furniture, never through walls

  void move(const World &world, Vector2 delta);
  void pushOut(const World &world);
};
