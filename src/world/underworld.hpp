#pragma once

#include "world/entrances.hpp"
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
//
// LANDINGS. Each entrance on the island comes out in a fixed room below. The
// caller passes where it wants them (entrances::landingWishes) and the maze
// snaps each to the nearest room no shift can touch, with its ladder, duct or
// lift against the room's top wall. This happens after generation and rolls
// nothing, so a seed's maze is the same with or without them.
// ============================================================================
struct Landing {
  int x, y;                   // the cell the player arrives on
  // The fixture leading up; -1 for a sinkhole. A duct or lift stands on the
  // floor against the wall, a ladder leans on the wall cell itself.
  int exitX = -1, exitY = -1;
};

class Underworld {
public:
  static constexpr int kWidth = 250, kHeight = 150;
  // Width of every shifting strip, in cells. The roadmap plans to vary this
  // per night as the run escalates; landing rooms must then stay clear of it.
  // Keep it >= 6: BSPLeaf::createRooms assumes a leaf at least 6 cells across
  // and its room-size distribution inverts below that.
  static constexpr int kZoneThickness = 14;
  static constexpr int kScrewdrivers = 5;

  // Runs the whole generation pipeline. ItemDatabase::init() must have run.
  // Landings come out in the order of `wishes`.
  explicit Underworld(unsigned int seed,
                      const std::vector<LandingWish> &wishes = {});

  Maze &maze() { return m_maze; }
  const Maze &maze() const { return m_maze; }

  // The centre of the middle room, in world pixels.
  Vector2 spawnPosition() const { return m_spawn; }

  // One more landing, for an entrance a drought exposed after the maze was
  // built. Its room is chosen like the others.
  void addLanding(const LandingWish &wish) { placeLanding(wish); }
  const std::vector<Landing> &landings() const { return m_landings; }
  // The landing whose fixture stands on one of the four cells beside (x, y),
  // or -1. Its index is the entrance's.
  int landingBeside(int x, int y) const;

  // Sees to it that a bat lies in the cupboard nearest (x, y) on foot, outside
  // the room that cell is in. Does nothing if one of the nearest few has one.
  void leaveBatNear(int x, int y);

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
  void placeLanding(const LandingWish &wish);

  unsigned int m_seed;
  int m_shiftCount = 0;
  Maze m_maze;
  Vector2 m_spawn{0.0f, 0.0f};
  std::vector<Landing> m_landings;
};
