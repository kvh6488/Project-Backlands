// ============================================================================
// The Run: what survives a state, and the random streams it hands out
// ============================================================================
#include "core/dev_panel.hpp"
#include "core/rng.hpp"
#include "items/crafting_system.hpp"
#include "items/item_database.hpp"
#include "states/maze_state.hpp"
#include "states/overworld_state.hpp"
#include "states/run.hpp"
#include <gtest/gtest.h>

namespace {

constexpr unsigned int kSeed = 1788480606u;

// Cells and items of the whole maze, as one comparable value.
std::vector<int> fingerprint(const Maze &maze) {
  std::vector<int> out;
  for (int y = 0; y < maze.getHeight(); ++y)
    for (int x = 0; x < maze.getWidth(); ++x)
      out.push_back(maze.getCell(x, y) * 1000 + (int)maze.getItem(x, y));
  return out;
}

std::vector<uint32_t> draw(std::mt19937 gen, int n) {
  std::vector<uint32_t> out;
  for (int i = 0; i < n; ++i)
    out.push_back(gen());
  return out;
}

class RunTest : public ::testing::Test {
protected:
  void SetUp() override {
    ItemDatabase::init();
    CraftingSystem::init();
  }
  UIManager ui{1280, 720};
  DevPanel panel;
};

} // namespace

// Qualified ::Run throughout: gtest's Test::Run() shadows it.

TEST_F(RunTest, MazeChangesSurviveATripToTheSurface) {
  ::Run run(kSeed);
  int x = 0, y = 0;
  {
    MazeState below(run, ui, panel);
    below.placePlayer();
    x = run.underworld().maze().toGridX(run.player.getPosition().x);
    y = run.underworld().maze().toGridY(run.player.getPosition().y);
    run.underworld().maze().setItem(x, y, ItemType::PENCIL);
  }
  {
    OverworldState above(run, ui, panel);
    above.placePlayer();
  }
  MazeState below(run, ui, panel);
  EXPECT_EQ(below.getMaze().getItem(x, y), ItemType::PENCIL);
}

TEST_F(RunTest, SurfaceChangesSurviveATripBelow) {
  ::Run run(kSeed);
  int px = -1, py = -1;
  {
    OverworldState above(run, ui, panel);
    Overworld &world = run.overworld();
    for (int r = 0; r < 60 && px < 0; ++r)
      if (world.removeProp(world.spawnX() + r, world.spawnY())) {
        px = world.spawnX() + r;
        py = world.spawnY();
      }
    ASSERT_GE(px, 0) << "no prop east of the spawn to remove";
  }
  { MazeState below(run, ui, panel); }
  OverworldState above(run, ui, panel);
  EXPECT_EQ(above.getWorld().changeCount(), 1);
  EXPECT_EQ(above.getWorld().propAt(px, py), PropType::NONE);
}

// Sleeping on the surface shifts the maze (Phase 7), so a shift must not need
// a MazeState.
TEST_F(RunTest, TheMazeCanShiftWhileThePlayerIsOnTheSurface) {
  ::Run run(kSeed);
  OverworldState above(run, ui, panel);
  const std::vector<int> before = fingerprint(run.underworld().maze());
  run.underworld().shiftZones();
  EXPECT_NE(before, fingerprint(run.underworld().maze()));
  EXPECT_EQ(run.underworld().shiftCount(), 1);
}

// Rolls made between two shifts used to leak into what the next one grew.
TEST_F(RunTest, AShiftIgnoresWhatOtherSystemsRolled) {
  ::Run quiet(kSeed), busy(kSeed);
  for (int i = 0; i < 1000; ++i) {
    busy.streams.magicBook();
    busy.streams.passOut();
    busy.streams.radiationFlicker();
  }
  quiet.underworld().shiftZones();
  busy.underworld().shiftZones();
  EXPECT_EQ(fingerprint(quiet.underworld().maze()),
            fingerprint(busy.underworld().maze()));
}

TEST_F(RunTest, ReseedReplacesBothWorlds) {
  // OverworldState holds a reference across this, so the island must not move.
  ::Run run(kSeed);
  Overworld &held = run.overworld();
  run.reseed(7u);
  EXPECT_EQ(&held, &run.overworld());
  EXPECT_EQ(held.island().seed(), 7u);
  EXPECT_EQ(fingerprint(run.underworld().maze()),
            fingerprint(::Run(7u).underworld().maze()));
}

TEST(RngTest, StreamsAreRepeatableAndUnrelated) {
  using rng::Stream;
  EXPECT_EQ(draw(rng::make(1, Stream::MAGIC_BOOK), 8),
            draw(rng::make(1, Stream::MAGIC_BOOK), 8));
  EXPECT_NE(draw(rng::make(1, Stream::MAGIC_BOOK), 8),
            draw(rng::make(1, Stream::PASS_OUT), 8));
  EXPECT_NE(draw(rng::make(1, Stream::MAGIC_BOOK), 8),
            draw(rng::make(2, Stream::MAGIC_BOOK), 8));
  EXPECT_NE(draw(rng::make(1, Stream::MAZE_SHIFT, 1), 8),
            draw(rng::make(1, Stream::MAZE_SHIFT, 2), 8));
}

TEST(RngTest, RangeIncludesBothEnds) {
  std::mt19937 gen = rng::make(1, rng::Stream::PASS_OUT);
  bool lo = false, hi = false;
  for (int i = 0; i < 1000; ++i) {
    int v = rng::range(gen, 0, 2);
    ASSERT_GE(v, 0);
    ASSERT_LE(v, 2);
    lo |= v == 0;
    hi |= v == 2;
  }
  EXPECT_TRUE(lo && hi);
}
