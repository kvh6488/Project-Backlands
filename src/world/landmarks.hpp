#pragma once

#include "world/entrances.hpp"
#include "world/island.hpp"
#include <cstdint>
#include <vector>

// ============================================================================
// Landmarks — things worth walking over to (roadmap Phase 6)
// ============================================================================
// Half of the entrances, picked at random, have one 15-30 tiles off: just out of sight of it, so finding
// the landmark says "search round here". The other half have to be found
// without. Most landmarks are LARGE (ruins, a stone circle); about 15 % are
// SMALL (an abandoned camp, a collapsed shack), which never stand on mountain.
// As many again stand where there is no entrance, spread evenly over the island,
// so a landmark is a good sign and not a promise.
//
// PIECES. A landmark is a list of pieces on fixed tiles - eight stones make a
// circle, broken walls and pillars a ruin. A piece is one sprite rooted on its
// bottom row of tiles, and is what blocks the player and what the renderer
// sorts by depth, so he can walk in among them.
//
// PLACEMENT is a pure function of the island and its entrances. Beside an
// entrance: random directions and distances until the ground fits. The empty
// ones: the shuffled list of coarse cells, first fit, like the entrances.
// ============================================================================
enum class LandmarkType : uint8_t { RUINS, STONE_CIRCLE, CAMP, SHACK, COUNT };

const char *landmarkId(LandmarkType t);
constexpr bool isLarge(LandmarkType t) {
  return t == LandmarkType::RUINS || t == LandmarkType::STONE_CIRCLE;
}

enum class PieceKind : uint8_t {
  STONE_A, STONE_B, STONE_C, TENT, FIREPIT, LOG, WALL_LONG, WALL_SHORT, PILLAR, STUMP,
  RUBBLE, SHACK, COUNT
};

struct Piece {
  PieceKind kind;
  int dx, dy; // its bottom-left tile, from the landmark's top-left
};
// Tiles a piece stands on, counted up from its bottom row. Rubble is stepped
// over.
constexpr Footprint footprintOf(PieceKind k) {
  switch (k) {
  case PieceKind::TENT: return {3, 2, true};
  case PieceKind::FIREPIT:
  case PieceKind::LOG: return {2, 1, true};
  case PieceKind::WALL_LONG: return {4, 1, true};
  case PieceKind::WALL_SHORT: return {2, 1, true};
  case PieceKind::RUBBLE: return {2, 1, false};
  case PieceKind::SHACK: return {5, 3, true};
  default: return {1, 1, true};
  }
}

struct Landmark {
  LandmarkType type;
  int x, y; // top-left tile
  int entrance = -1; // the one it marks, or -1

  int width() const;
  int height() const;
  const std::vector<Piece> &pieces() const;
  int centreX() const { return x + width() / 2; }
  int centreY() const { return y + height() / 2; }
  bool contains(int tx, int ty, int margin = 0) const {
    return tx >= x - margin && tx < x + width() + margin && ty >= y - margin &&
           ty < y + height() + margin;
  }
  bool blocks(int tx, int ty) const;
  // Tiles no tree may grow on: a margin, deeper below for the crowns.
  bool keepsClear(int tx, int ty) const {
    return tx >= x - 2 && tx < x + width() + 2 && ty >= y - 1 && ty < y + height() + 5;
  }
};

namespace landmarks {

// Tiles of ground between an entrance and its landmark, edge to edge.
inline constexpr int kNearGap = 15, kFarGap = 30;
// An empty one keeps this far from every entrance and landmark.
inline constexpr int kEmptySpacing = 300;
// The share, in percent, that are small.
inline constexpr int kSmallShare = 15;
inline constexpr int kSpawnGap = 20; // and this far from where the run starts

// Tiles between a landmark and an entrance, diagonals counting 1.
int gapBetween(const Landmark &l, const Entrance &e);

std::vector<Landmark> place(const Island &island, const std::vector<Entrance> &entrances);

} // namespace landmarks
