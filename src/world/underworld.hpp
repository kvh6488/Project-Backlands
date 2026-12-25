#pragma once

#include "world/maze.hpp"
#include <raylib.h>
#include <vector>

// ============================================================================
// Underworld — the maze together with the rules that build and change it
// ============================================================================
// Maze is the grid: it stores cells and answers questions about them. This is
// what happens TO that grid over a run - the generation pipeline, and the
// shifts that tear strips out and grow them back.
//
// It belongs to the Run, not to MazeState, because the maze has to exist and
// keep changing while the player is somewhere else: sleeping on the surface
// shifts it. Nothing here draws, reads input or knows where the player is, so
// a shift can be asked for from either state.
//
// DETERMINISM. The first layout is a function of the seed, and shift N is a
// function of (seed, N) on top of the layout before it. Each shift gets its
// own random stream (core/rng.hpp) for the walls and the items alike, so
// nothing the player did in between can change what grows back.
// ============================================================================
class Underworld {
public:
  static constexpr int kWidth = 250, kHeight = 150;

  // Runs the whole generation pipeline. ItemDatabase::init() must have run.
  explicit Underworld(unsigned int seed);

  Maze &maze() { return m_maze; }
  const Maze &maze() const { return m_maze; }

  // The centre of the middle room, in world pixels.
  Vector2 spawnPosition() const { return m_spawn; }

  // Erases the eight tic-tac-toe strips, regrows them, and puts back exactly
  // the items that were lost. Whoever calls this while the maze is on screen
  // must mark the cached maps dirty (see MazeState::shiftZones).
  void shiftZones();
  int shiftCount() const { return m_shiftCount; }

  // The eight shifting strips, derived from the world's dimensions rather than
  // hardcoded to 250x150. A pure function of its arguments.
  static std::vector<Maze::Room> buildTicTacToeZones(int width, int height,
                                                     int thickness);

private:
  void generate();

  // Width of every shifting strip, in cells. The roadmap plans to vary this
  // per night as the run escalates.
  // Keep it >= 6: BSPLeaf::createRooms assumes a leaf at least 6 cells across
  // and its room-size distribution inverts below that.
  int m_zoneThickness = 14;

  unsigned int m_seed;
  int m_shiftCount = 0;
  Maze m_maze;
  Vector2 m_spawn{0.0f, 0.0f};
};
