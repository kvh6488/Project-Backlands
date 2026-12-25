// ============================================================================
// Entrances: where they stand, where they come out, what opens them, and the
// walk between the two worlds
// ============================================================================
#include "core/dev_panel.hpp"
#include "items/crafting_system.hpp"
#include "items/item_database.hpp"
#include "states/entrance_rules.hpp"
#include "states/maze_state.hpp"
#include "states/overworld_state.hpp"
#include "states/run.hpp"
#include "states/travel.hpp"
#include <cmath>
#include <gtest/gtest.h>
#include <map>
#include <set>

namespace {

constexpr uint32_t kSeeds[] = {1, 2, 3, 7, 38, 41, 1788480606u};

// Islands take a moment to build in Debug, so the suites share them.
const Overworld &worldOf(uint32_t seed) {
  static std::map<uint32_t, Overworld> worlds;
  auto it = worlds.find(seed);
  if (it == worlds.end())
    it = worlds.emplace(seed, Overworld(seed)).first;
  return it->second;
}

int countOf(const std::vector<Entrance> &list, EntranceType t) {
  int n = 0;
  for (const Entrance &e : list)
    n += e.type == t;
  return n;
}

Underworld mazeUnder(const Overworld &w, uint32_t seed) {
  return Underworld(seed, entrances::landingWishes(w.island(), w.entrances(),
                                                   Underworld::kWidth,
                                                   Underworld::kHeight));
}

// Is there ground for a sinkhole outside the near ring? Not on every island.
bool hasFarWetland(const Overworld &w) {
  const IslandMap &map = w.island().map();
  const int k = IslandConfig::kCoarse;
  for (int c = 0; c < map.n * map.n; ++c) {
    const int x = (c % map.n) * k + k / 2, y = (c / map.n) * k + k / 2;
    if (map.lake[c] < 0 &&
        map.oceanDist[c] >= (float)entrances::kOceanMargin / k + 1.0f &&
        std::hypot(x - w.spawnX(), y - w.spawnY()) >= entrances::kNearestMin &&
        entrances::groundSuits(w.island(), EntranceType::SINKHOLE, x, y))
      return true;
  }
  return false;
}

class EntranceTest : public ::testing::Test {
protected:
  void SetUp() override {
    ItemDatabase::init();
    CraftingSystem::init();
  }
  UIManager ui{1280, 720};
  DevPanel panel;
};

} // namespace

// --- Where they stand -------------------------------------------------------

TEST_F(EntranceTest, FourToSixWithOneOfEachAndHatchesOnTop) {
  std::set<size_t> counts;
  for (uint32_t seed : kSeeds) {
    const auto &list = worldOf(seed).entrances();
    counts.insert(list.size());
    EXPECT_GE(list.size(), 4u) << seed;
    EXPECT_LE(list.size(), 6u) << seed;
    EXPECT_EQ(countOf(list, EntranceType::VENT), 1) << seed;
    EXPECT_EQ(countOf(list, EntranceType::LIFT), 1) << seed;
    // No wetland far enough out: a hatch in place of the sinkhole.
    const int holes = hasFarWetland(worldOf(seed)) ? 1 : 0;
    EXPECT_EQ(countOf(list, EntranceType::SINKHOLE), holes) << seed;
    EXPECT_EQ(countOf(list, EntranceType::HATCH), (int)list.size() - 2 - holes) << seed;
  }
  EXPECT_FALSE(hasFarWetland(worldOf(7))) << "seed 7 no longer covers the swap";
  EXPECT_GT(counts.size(), 1u) << "every island has the same number";
}

TEST_F(EntranceTest, EachStandsOnItsOwnKindOfGround) {
  for (uint32_t seed : kSeeds) {
    const Overworld &w = worldOf(seed);
    for (const Entrance &e : w.entrances()) {
      const Biome b = w.biomeAt((int)e.centreX(), (int)e.centreY());
      EXPECT_FALSE(isWater(b)) << seed;
      EXPECT_NE(b, Biome::BEACH) << seed;
      if (e.type == EntranceType::SINKHOLE) {
        EXPECT_EQ(b, Biome::WETLAND) << seed;
      }
      if (e.type == EntranceType::LIFT) {
        EXPECT_EQ(b, Biome::MOUNTAIN) << seed;
      }
    }
  }
}

TEST_F(EntranceTest, NoneIsNearTheOcean) {
  for (uint32_t seed : kSeeds) {
    const Island &isl = worldOf(seed).island();
    for (const Entrance &e : worldOf(seed).entrances())
      for (int a = 0; a < 32; ++a)
        for (int r = 4; r <= entrances::kOceanMargin; r += 2) {
          const float t = a * 6.2831853f / 32.0f;
          ASSERT_NE(isl.sample((int)(e.centreX() + r * std::cos(t)),
                               (int)(e.centreY() + r * std::sin(t))).biome,
                    Biome::OCEAN) << seed << " " << entranceId(e.type) << " at " << r;
        }
  }
}

TEST_F(EntranceTest, SpacedApartWithTheNearestAFewMinutesOut) {
  for (uint32_t seed : kSeeds) {
    const Overworld &w = worldOf(seed);
    const auto &list = w.entrances();
    float nearest = 1e9f;
    for (size_t i = 0; i < list.size(); ++i) {
      const float home = std::hypot(list[i].centreX() - w.spawnX(),
                                    list[i].centreY() - w.spawnY());
      if (list[i].type != EntranceType::LIFT)
        nearest = std::min(nearest, home);
      for (size_t j = 0; j < i; ++j)
        EXPECT_GE(std::hypot(list[i].centreX() - list[j].centreX(),
                             list[i].centreY() - list[j].centreY()),
                  entrances::kMinSpacing - 4.0f) << seed;
    }
    EXPECT_GE(nearest, entrances::kNearestMin - 4.0f) << seed;
    EXPECT_LE(nearest, entrances::kNearestMax + 4.0f) << seed;
  }
}

TEST_F(EntranceTest, TheLiftIsNearestTheMiddleOfTheMap) {
  for (uint32_t seed : kSeeds) {
    const Overworld &w = worldOf(seed);
    auto fromMiddle = [&](const Entrance &e) {
      return std::hypot(e.centreX() - w.getWidth() / 2.0f,
                        e.centreY() - w.getHeight() / 2.0f);
    };
    float lift = 1e9f;
    for (const Entrance &e : w.entrances())
      if (e.type == EntranceType::LIFT)
        lift = fromMiddle(e);
    EXPECT_LE(lift, entrances::kLiftReach + 4.0f) << seed;
    for (const Entrance &e : w.entrances())
      if (e.type != EntranceType::LIFT) {
        EXPECT_GT(fromMiddle(e), lift) << seed << " " << entranceId(e.type);
      }
  }
}

TEST_F(EntranceTest, SameSeedSameEntrancesAndPropsKeepOff) {
  const Overworld &a = worldOf(1);
  const Overworld b(1);
  ASSERT_EQ(a.entrances().size(), b.entrances().size());
  for (size_t i = 0; i < a.entrances().size(); ++i) {
    const Entrance &e = a.entrances()[i];
    EXPECT_EQ(e.x, b.entrances()[i].x);
    EXPECT_EQ(e.y, b.entrances()[i].y);
    for (int y = e.y - 4; y < e.y + 12; ++y)
      for (int x = e.x - 4; x < e.x + 8; ++x)
        if (e.keepsClear(x, y)) {
          EXPECT_EQ(a.propAt(x, y), PropType::NONE);
        }
    const bool solid = footprintOf(e.type).solid;
    EXPECT_EQ(a.isSolid(e.x, e.y), solid);
    EXPECT_FALSE(a.isSolid(e.arriveX(), e.arriveY()));
    EXPECT_EQ(a.entranceNear(e.x, e.y, 0), (int)i);
  }
}

// --- Where they come out ----------------------------------------------------

TEST_F(EntranceTest, TheMazeLiesUnderTheIsland) {
  const LandBounds land{800, 800, 3199, 3199};
  int cx, cy;
  entrances::mazeCellUnder(land, 800, 800, 250, 150, cx, cy);
  EXPECT_EQ(cx, 0);
  EXPECT_EQ(cy, 0);
  entrances::mazeCellUnder(land, 3199, 3199, 250, 150, cx, cy);
  EXPECT_EQ(cx, 249);
  EXPECT_EQ(cy, 149);
  entrances::mazeCellUnder(land, 2000, 2000, 250, 150, cx, cy);
  EXPECT_EQ(cx, 125);
  EXPECT_EQ(cy, 75);
}

// West stays west and north stays north, for any two far enough apart that
// snapping to a room cannot swap them.
TEST_F(EntranceTest, LandingsKeepTheEntrancesOrder) {
  for (uint32_t seed : kSeeds) {
    const Overworld &w = worldOf(seed);
    const Underworld below = mazeUnder(w, seed);
    const auto wishes = entrances::landingWishes(w.island(), w.entrances(), 250, 150);
    ASSERT_EQ(below.landings().size(), w.entrances().size());
    for (size_t i = 0; i < wishes.size(); ++i) {
      const Landing &a = below.landings()[i];
      EXPECT_LE(std::hypot(a.x - wishes[i].cx, a.y - wishes[i].cy), 23.0)
          << "seed " << seed << " " << entranceId(wishes[i].type);
      for (size_t j = 0; j < i; ++j) {
        const Landing &b = below.landings()[j];
        if (std::abs(wishes[i].cx - wishes[j].cx) > 46) {
          EXPECT_EQ(a.x < b.x, wishes[i].cx < wishes[j].cx) << seed;
        }
        if (std::abs(wishes[i].cy - wishes[j].cy) > 46) {
          EXPECT_EQ(a.y < b.y, wishes[i].cy < wishes[j].cy) << seed;
        }
      }
    }
  }
}

TEST_F(EntranceTest, LandingsAndScrewdriversSurviveEveryShift) {
  for (uint32_t seed : {1u, 38u}) {
    Underworld below = mazeUnder(worldOf(seed), seed);
    auto check = [&](int shift) {
      int screwdrivers = 0;
      const Maze &m = below.maze();
      for (int y = 0; y < m.getHeight(); ++y)
        for (int x = 0; x < m.getWidth(); ++x)
          if (m.getItem(x, y) == ItemType::CUPBOARD && m.hasCupboardInventory(x, y))
            for (const InventorySlot &s : below.maze().getCupboardInventory(x, y))
              screwdrivers += s.type == ItemType::SCREWDRIVER;
      EXPECT_EQ(screwdrivers, Underworld::kScrewdrivers) << "shift " << shift;
      for (size_t i = 0; i < below.landings().size(); ++i) {
        const Landing &l = below.landings()[i];
        EXPECT_EQ(m.getCell(l.x, l.y), Maze::CELL_ROOM) << "shift " << shift;
        EXPECT_FALSE(m.isSolid(l.x, l.y)) << "shift " << shift;
        if (l.exitX < 0)
          continue;
        EXPECT_EQ(m.getItemState(l.exitX, l.exitY), (int)i + 1) << "shift " << shift;
        EXPECT_EQ(below.landingBeside(l.x, l.y), (int)i);
        // A ladder is on the wall; the others stand in front of it.
        const int wall = m.getItem(l.exitX, l.exitY) == ItemType::LADDER
                             ? l.exitY : l.exitY - 1;
        EXPECT_EQ(l.y, l.exitY + 1);
        for (int dx = -1; dx <= 1; ++dx)
          EXPECT_EQ(m.getCell(l.exitX + dx, wall), Maze::CELL_WALL) << "shift " << shift;
      }
    };
    check(0);
    for (int shift = 1; shift <= 20; ++shift)
      below.shiftZones();
    check(20);
  }
}

// The named debug seeds were chosen for their mazes, so landings must not
// change a cell or an item apart from their own fixtures.
TEST_F(EntranceTest, LandingsDoNotReRollTheMaze) {
  const Underworld plain(1);
  const Underworld with = mazeUnder(worldOf(1), 1);
  for (int y = 0; y < plain.maze().getHeight(); ++y)
    for (int x = 0; x < plain.maze().getWidth(); ++x) {
      ASSERT_EQ(plain.maze().getCell(x, y), with.maze().getCell(x, y));
      const ItemType item = with.maze().getItem(x, y);
      if (item < ItemType::LADDER) {
        ASSERT_EQ(plain.maze().getItem(x, y), item);
      }
    }
}

// --- Opening them -----------------------------------------------------------

TEST_F(EntranceTest, AHatchCostsAStickAndHalfTheBarOnce) {
  Entrance hatch{EntranceType::HATCH, 0, 0};
  Player p({0, 0});
  EXPECT_EQ(tryFromAbove(hatch, p, false), TryResult::LOCKED);
  EXPECT_EQ(tryFromAbove(hatch, p, true), TryResult::NEEDS_STICK);
  p.addItem(ItemType::STICK);
  p.addItem(ItemType::STICK);

  p.vitals().stamina = 0.4f;
  EXPECT_EQ(tryFromAbove(hatch, p, true), TryResult::TOO_TIRED);
  EXPECT_FLOAT_EQ(p.vitals().stamina, 0.4f) << "a failed try is free";
  EXPECT_FALSE(hatch.opened);

  p.vitals().stamina = 0.75f;
  EXPECT_EQ(tryFromAbove(hatch, p, true), TryResult::OPENED);
  EXPECT_FLOAT_EQ(p.vitals().stamina, 0.25f);
  EXPECT_EQ(p.getInventory()[0].count, 1) << "one stick stays in the hatch";
  EXPECT_EQ(tryFromAbove(hatch, p, true), TryResult::GO_IN);
  EXPECT_FLOAT_EQ(p.vitals().stamina, 0.25f);
}

TEST_F(EntranceTest, AVentNeedsTheScrewdriverAndKeepsIt) {
  Entrance vent{EntranceType::VENT, 0, 0};
  Player p({0, 0});
  EXPECT_EQ(tryFromAbove(vent, p, true), TryResult::NEEDS_SCREWDRIVER);
  p.addItem(ItemType::SCREWDRIVER);
  EXPECT_EQ(tryFromAbove(vent, p, true), TryResult::OPENED);
  EXPECT_TRUE(p.hasIngredient(ItemType::SCREWDRIVER));
  EXPECT_FLOAT_EQ(p.vitals().stamina, 1.0f);
}

TEST_F(EntranceTest, ALiftOnlyWaitsForDayTen) {
  Entrance lift{EntranceType::LIFT, 0, 0};
  Player p({0, 0});
  EXPECT_EQ(tryFromAbove(lift, p, false), TryResult::LOCKED);
  EXPECT_EQ(tryFromAbove(lift, p, true), TryResult::GO_IN);
}

TEST_F(EntranceTest, TheMazeStirsOnlyOnceUnlockedAndDiscovered) {
  ::Run found(1), never(1), late(1);
  found.overworld().entrances()[0].discovered = true;
  never.overworld();
  late.overworld();
  auto toDay = [](::Run &r, int day) {
    r.calendar.setDay(day, 8.0f);
    r.advance();
  };
  toDay(found, 9);
  EXPECT_FALSE(found.entrancesUnlocked());
  EXPECT_EQ(found.stirDay, -1);
  toDay(found, 10);
  toDay(found, 12);
  EXPECT_EQ(found.stirDay, 10); // the later of the two, and it does not move

  toDay(never, 30);
  EXPECT_TRUE(never.entrancesUnlocked());
  EXPECT_EQ(never.stirDay, -1);

  toDay(late, 24);
  late.overworld().entrances()[1].discovered = true;
  toDay(late, 25);
  EXPECT_EQ(late.stirDay, 25);
}

TEST_F(EntranceTest, FromBelowOnlyWhatWasOpenedAboveOpensFreely) {
  std::mt19937 roll(1);
  Player p({0, 0});
  Entrance lift{EntranceType::LIFT, 0, 0}, hatch{EntranceType::HATCH, 0, 0},
      vent{EntranceType::VENT, 0, 0};
  EXPECT_EQ(tryFromBelow(lift, p, 0, roll), TryResult::GO_IN);
  hatch.opened = vent.opened = true;
  EXPECT_EQ(tryFromBelow(hatch, p, 0, roll), TryResult::GO_IN);
  EXPECT_EQ(tryFromBelow(vent, p, 0, roll), TryResult::GO_IN);
  EXPECT_FLOAT_EQ(p.vitals().health, 1.0f);
  EXPECT_FLOAT_EQ(p.vitals().stamina, 1.0f);

  vent.opened = false;
  EXPECT_EQ(tryFromBelow(vent, p, 0, roll), TryResult::NEEDS_SCREWDRIVER);
  EXPECT_FLOAT_EQ(p.vitals().health, 1.0f) << "nothing was pushed yet";
  p.addItem(ItemType::SCREWDRIVER);
  const TryResult r = tryFromBelow(vent, p, 0, roll);
  EXPECT_TRUE(r == TryResult::GO_IN || r == TryResult::PUSH_FAILED);
  EXPECT_FLOAT_EQ(p.vitals().health, 0.65f);
  EXPECT_FLOAT_EQ(p.vitals().stamina, 0.5f);
  EXPECT_TRUE(p.hasIngredient(ItemType::SCREWDRIVER));
}

TEST_F(EntranceTest, APushGivesFourTimesInTenAndElseJamsForTheSeason) {
  std::mt19937 roll(1);
  Player p({0, 0});
  int gave = 0;
  for (int i = 0; i < 2000; ++i) {
    Entrance hatch{EntranceType::HATCH, 0, 0};
    p.vitals() = Vitals{};
    const bool out = tryFromBelow(hatch, p, 3, roll) == TryResult::GO_IN;
    gave += out;
    EXPECT_FALSE(hatch.opened) << "it falls shut behind the player";
    EXPECT_EQ(hatch.jammedSeason, out ? -1 : 3);
  }
  EXPECT_NEAR(gave / 2000.0, 0.4, 0.04);

  Entrance hatch{EntranceType::HATCH, 0, 0};
  hatch.jammedSeason = 3;
  p.vitals() = Vitals{};
  EXPECT_EQ(tryFromBelow(hatch, p, 3, roll), TryResult::JAMMED);
  EXPECT_FLOAT_EQ(p.vitals().stamina, 1.0f);
  EXPECT_NE(tryFromBelow(hatch, p, 4, roll), TryResult::JAMMED);
  p.vitals().stamina = 0.4f;
  EXPECT_EQ(tryFromBelow(hatch, p, 5, roll), TryResult::TOO_TIRED);
  // A stick from above gets round the jam.
  p.vitals() = Vitals{};
  p.addItem(ItemType::STICK);
  hatch.jammedSeason = 5;
  EXPECT_EQ(tryFromAbove(hatch, p, true), TryResult::OPENED);
  EXPECT_EQ(tryFromBelow(hatch, p, 5, roll), TryResult::GO_IN);
}

// --- Landmarks --------------------------------------------------------------

TEST_F(EntranceTest, HalfTheEntrancesHaveALandmarkAndAsManyStandAlone) {
  for (uint32_t seed : kSeeds) {
    const Overworld &w = worldOf(seed);
    const int n = (int)w.entrances().size();
    std::vector<int> marks(n, 0);
    int alone = 0;
    for (const Landmark &l : w.landmarks()) {
      if (l.entrance >= 0) {
        ++marks[l.entrance];
        const int gap = landmarks::gapBetween(l, w.entrances()[l.entrance]);
        EXPECT_GE(gap, landmarks::kNearGap) << seed;
        EXPECT_LE(gap, landmarks::kFarGap) << seed;
      } else {
        ++alone;
        for (const Entrance &e : w.entrances())
          EXPECT_GE(std::hypot(e.centreX() - l.centreX(), e.centreY() - l.centreY()),
                    landmarks::kEmptySpacing - 1) << seed;
      }
      for (int y = l.y; y < l.y + l.height(); ++y)
        for (int x = l.x; x < l.x + l.width(); ++x) {
          const Biome b = w.biomeAt(x, y);
          EXPECT_FALSE(isWater(b) || b == Biome::BEACH) << seed;
          EXPECT_FALSE(b == Biome::MOUNTAIN && !isLarge(l.type)) << seed;
          EXPECT_EQ(w.propAt(x, y), PropType::NONE) << seed;
          EXPECT_EQ(w.isSolid(x, y), l.blocks(x, y)) << seed;
        }
    }
    int marked = 0;
    for (int i = 0; i < n; ++i) {
      EXPECT_LE(marks[i], 1) << seed;
      marked += marks[i];
    }
    EXPECT_GE(marked, n / 2) << seed;
    EXPECT_LE(marked, (n + 1) / 2) << seed;
    EXPECT_EQ(alone, marked) << seed;
  }
}

TEST_F(EntranceTest, YouCanWalkIntoAStoneCircleButNotThroughItsStones) {
  const Landmark circle{LandmarkType::STONE_CIRCLE, 10, 20};
  int stones = 0;
  for (int y = 20; y < 20 + circle.height(); ++y)
    for (int x = 10; x < 10 + circle.width(); ++x)
      stones += circle.blocks(x, y);
  EXPECT_EQ(stones, 8);
  EXPECT_FALSE(circle.blocks(circle.centreX(), circle.centreY()));
  EXPECT_FALSE(circle.blocks(9, 20));
}

// --- Vitals and sticks ------------------------------------------------------

TEST_F(EntranceTest, SprintingTiresAndABreatherRests) {
  Vitals v;
  auto run = [&](float seconds, bool sprinting) {
    for (int i = 0; i < (int)(60 * seconds); ++i)
      v.update(1.0f / 60.0f, sprinting);
  };
  run(Vitals::kSprintSeconds / 2.0f, true);
  EXPECT_NEAR(v.stamina, 0.5f, 0.01f);
  run(Vitals::kRefillDelay, false);
  EXPECT_NEAR(v.stamina, 0.5f, 0.01f) << "nothing comes back at once";
  run(Vitals::kSprintSeconds, true);
  EXPECT_TRUE(v.winded);
  EXPECT_FALSE(v.spend(Vitals::kPryCost));
  run(Vitals::kRefillDelay + Vitals::kRefillSeconds, false);
  EXPECT_FALSE(v.winded);
  EXPECT_NEAR(v.stamina, 1.0f, 0.02f);
  for (int i = 0; i < 3; ++i)
    v.hurt(0.35f);
  EXPECT_TRUE(v.dead());
}

TEST_F(EntranceTest, APlainMushroomHealsAndIsNotWastedOnAFullBar) {
  Player p({0, 0});
  p.addItem(ItemType::MUSHROOM);
  p.consumeItem(0);
  EXPECT_EQ(p.getInventory()[0].count, 1);
  p.vitals().hurt(0.5f);
  p.consumeItem(0);
  Overworld w(1);
  for (int i = 0; i < 40; ++i) // eating takes half a second
    p.update(w, 1.0f / 60.0f, InputState{});
  EXPECT_FLOAT_EQ(p.vitals().health, 0.5f + Vitals::kMushroomHeal);
  EXPECT_EQ(p.getInventory()[0].type, ItemType::NONE);
}

TEST_F(EntranceTest, LooseSticksLieInForestAndComeBack) {
  Overworld w(1);
  int sx = -1, sy = -1, forest = 0, sticks = 0;
  for (int y = w.spawnY() - 150; y < w.spawnY() + 150; ++y)
    for (int x = w.spawnX() - 150; x < w.spawnX() + 150; ++x) {
      forest += w.biomeAt(x, y) == Biome::FOREST;
      if (w.getItem(x, y) != ItemType::STICK)
        continue;
      ++sticks;
      ASSERT_EQ(w.biomeAt(x, y), Biome::FOREST);
      ASSERT_FALSE(w.isSolid(x, y)) << "a stick must not block the way";
      sx = x;
      sy = y;
    }
  ASSERT_GE(sx, 0);
  EXPECT_NEAR((double)forest / sticks, Overworld::kStickRarity, Overworld::kStickRarity * 0.7);

  auto toDay = [&w](int day) {
    Calendar cal;
    cal.setDay(day, 12.0f);
    w.setDate(cal);
  };
  toDay(4);
  w.setItem(sx, sy, ItemType::NONE);
  EXPECT_EQ(w.getItem(sx, sy), ItemType::NONE);
  w.retainAround(0, 0, 0); // the chunk goes, the record stays
  toDay(4 + Overworld::kStickRegrowDays - 1);
  EXPECT_EQ(w.getItem(sx, sy), ItemType::NONE);
  toDay(4 + Overworld::kStickRegrowDays);
  EXPECT_EQ(w.getItem(sx, sy), ItemType::STICK);
}

// Falling into a sinkhole before the "I wonder" thought got a turn must still
// count as finding it: there is no way back up through it to do so later.
TEST_F(EntranceTest, GoingInCountsAsFindingIt) {
  ::Run run(1);
  run.calendar.setDay(12, 8.0f);
  int hole = 0;
  while (run.overworld().entrances()[hole].type != EntranceType::SINKHOLE)
    ++hole;
  const Entrance &e = run.overworld().entrances()[hole];
  OverworldState state(run, ui, panel, nullptr, 1.5f,
                       Arrival::tile((int)e.centreX(), (int)e.centreY()));
  state.placePlayer();
  state.update(1.0f / 60.0f, InputState{}); // Lisa's prompt goes up, he falls
  EXPECT_TRUE(run.saidLisa);
  EXPECT_TRUE(e.discovered);
  state.update(1.0f / 60.0f, InputState{});
  EXPECT_EQ(run.stirDay, 12);
}

// --- The trip ---------------------------------------------------------------

TEST_F(EntranceTest, ArrivingBelowAndAboveLandsAtTheSameEntrance) {
  ::Run run(1);
  run.player.addItem(ItemType::PENCIL);
  const float cell = (float)grid::CELL;
  for (size_t i = 0; i < run.overworld().entrances().size(); ++i) {
    MazeState below(run, ui, panel, nullptr, 1.5f, Arrival::through((int)i));
    below.placePlayer();
    const Landing &l = run.underworld().landings()[i];
    EXPECT_EQ(run.underworld().maze().toGridX(run.player.getPosition().x), l.x);
    EXPECT_EQ(run.underworld().maze().toGridY(run.player.getPosition().y), l.y);

    OverworldState above(run, ui, panel, nullptr, 1.5f, Arrival::through((int)i));
    above.placePlayer();
    const Entrance &e = run.overworld().entrances()[i];
    EXPECT_FLOAT_EQ(run.player.getPosition().x, (e.arriveX() + 0.5f) * cell);
    EXPECT_TRUE(e.discovered);
  }
  EXPECT_EQ(run.entryDay, 0);
  EXPECT_TRUE(run.player.hasIngredient(ItemType::PENCIL));
}

TEST_F(EntranceTest, EveryTripIsBlackWhereItsHalvesMeet) {
  const Vector2 out{100, 200}, in{100, 150};
  for (int t = 0; t < (int)EntranceType::COUNT; ++t)
    for (bool below : {false, true}) {
      Travel trip;
      EXPECT_FALSE(trip.active());
      EXPECT_FLOAT_EQ(trip.black(), 0.0f);

      trip.begin(Travel::Half::LEAVING, below, (EntranceType)t, 0, out, in);
      EXPECT_FLOAT_EQ(trip.black(), 0.0f);
      EXPECT_FLOAT_EQ(trip.position().y, out.y) << "starts where the player stood";
      trip.tick(trip.length());
      EXPECT_TRUE(trip.finished());
      EXPECT_FLOAT_EQ(trip.black(), 1.0f);

      trip.begin(Travel::Half::ARRIVING, below, (EntranceType)t, 0, out, in);
      EXPECT_FLOAT_EQ(trip.black(), 1.0f);
      trip.tick(trip.length());
      EXPECT_FLOAT_EQ(trip.black(), 0.0f);
      // Control comes back with the sprite whole and the lift shut.
      const PlayerPose p = trip.pose();
      EXPECT_FLOAT_EQ(p.dy, 0.0f);
      EXPECT_LT(p.clipTop, -1000.0f);
      EXPECT_GT(p.clipBottom, 1000.0f);
      EXPECT_FLOAT_EQ(p.scale, 1.0f);
      EXPECT_FLOAT_EQ(p.spin, 0.0f);
      EXPECT_FLOAT_EQ(trip.liftDoors(), 0.0f);
      if ((EntranceType)t != EntranceType::SINKHOLE) {
        EXPECT_FLOAT_EQ(trip.position().y, out.y);
      }
    }
}

// He passes the edge of a hatch, vent or duct and is gone: at the far end of
// the climb the whole sprite is outside the opening.
TEST_F(EntranceTest, ClimbersAreOnlySeenThroughTheOpening) {
  const Vector2 out{100, 200}, in{100, 168};
  for (EntranceType t : {EntranceType::HATCH, EntranceType::VENT})
    for (bool below : {false, true}) {
      Travel trip;
      trip.begin(Travel::Half::LEAVING, below, t, 0, out, in);
      trip.tick(1.45f);
      const PlayerPose p = trip.pose();
      if (below) {
        EXPECT_LE(p.dy + 16.0f, p.clipTop);
      } else {
        EXPECT_GE(p.dy - 16.0f, p.clipBottom);
      }
      EXPECT_FLOAT_EQ(p.scale, 1.0f);
    }
}

// A map made on the surface has nothing to show; it must not be spoiled, nor
// draw itself on the next trip down.
TEST_F(EntranceTest, AMapMadeOnTheSurfaceStaysBlank) {
  Player p({0, 0});
  p.addItem(ItemType::MAP);
  p.consumeItem(0);
  ASSERT_EQ(p.takeEvents(), std::vector{PlayerEvent::MAP_CRAFTED});
  p.blankMap(p.getLastConsumedMapId());
  EXPECT_EQ(p.getInventory()[0].instanceId, 0);
  p.consumeItem(0);
  EXPECT_EQ(p.takeEvents(), std::vector{PlayerEvent::MAP_CRAFTED}) << "using it below draws it";
}
