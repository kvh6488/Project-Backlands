// ============================================================================
// Seasons and the entrances: extreme weather, snow, floods, droughts, the
// snapping stick, and the seasons running faster below
// ============================================================================
#include "items/crafting_system.hpp"
#include "items/item_database.hpp"
#include "states/entrance_rules.hpp"
#include "states/run.hpp"
#include "world/weather.hpp"
#include <gtest/gtest.h>
#include <set>

namespace {

constexpr int64_t kDay = Calendar::kTicksPerDay;
constexpr int64_t kMinute = 60 * Calendar::kTicksPerSecond;

Calendar dateOf(int day, float hour = 12.0f) {
  Calendar c;
  c.setDay(day, hour);
  return c;
}

// The run day and ticks at which season `s`'s event starts.
void toEvent(Calendar &cal, uint32_t seed, int season) {
  cal.ticks += weather::eventOf(seed, season).start - cal.seasonTicks();
}

class WeatherTest : public ::testing::Test {
protected:
  void SetUp() override {
    ItemDatabase::init();
    CraftingSystem::init();
  }
};

} // namespace

TEST_F(WeatherTest, OneEventASeasonOfTheRightKindAndLength) {
  for (uint32_t seed = 1; seed <= 200; ++seed) {
    for (int season = 0; season < 8; ++season) {
      const weather::Event e = weather::eventOf(seed, season);
      EXPECT_GE(e.length, 8 * kMinute);
      EXPECT_LE(e.length, 12 * kMinute);
      // Inside its season, and inside one day of it.
      EXPECT_GE(e.start, season * 20 * kDay);
      EXPECT_LE(e.start + e.length, (season + 1) * 20 * kDay);
      EXPECT_EQ(e.start / kDay, (e.start + e.length - 1) / kDay);
      const weather::Type want[] = {weather::Type::STORM, weather::Type::HEATWAVE,
                                    weather::Type::STORM, weather::Type::BLIZZARD};
      EXPECT_EQ(e.type, want[season % 4]);
    }
  }
}

TEST_F(WeatherTest, ItBuildsUpHoldsAndDiesAway) {
  Calendar cal;
  toEvent(cal, 7, 2);
  const int64_t length = weather::eventOf(7, 2).length;
  EXPECT_LT(weather::at(7, cal).strength, 0.01f);
  cal.ticks -= 1;
  EXPECT_FALSE(weather::at(7, cal).active());
  cal.ticks += length / 2;
  EXPECT_FLOAT_EQ(weather::at(7, cal).strength, 1.0f);
  cal.ticks += length - length / 2;
  EXPECT_TRUE(weather::at(7, cal).active());
  cal.ticks += 1;
  EXPECT_FALSE(weather::at(7, cal).active());
}

TEST_F(WeatherTest, AboutEveryOtherSummerEndsInDrought) {
  int dry = 0;
  for (uint32_t seed = 1; seed <= 1000; ++seed) {
    dry += weather::droughtIn(seed, 1);
    EXPECT_FALSE(weather::droughtIn(seed, 0) || weather::droughtIn(seed, 2) ||
                 weather::droughtIn(seed, 3));
  }
  EXPECT_NEAR(dry, 500, 60);
  uint32_t seed = 1;
  while (!weather::droughtIn(seed, 1))
    ++seed;
  EXPECT_FALSE(weather::drought(seed, dateOf(19))); // day 10 of summer
  EXPECT_TRUE(weather::drought(seed, dateOf(20)));
  EXPECT_TRUE(weather::drought(seed, dateOf(29)));
  EXPECT_FALSE(weather::drought(seed, dateOf(30))); // autumn
}

TEST_F(WeatherTest, LakesSinkOverTheFirstDayAndFillOverTheLast) {
  uint32_t seed = 1;
  while (!weather::droughtIn(seed, 1))
    ++seed;
  EXPECT_LT(weather::droughtLevel(seed, dateOf(20, 0.1f)), 0.01f);
  EXPECT_NEAR(weather::droughtLevel(seed, dateOf(20, 12.0f)), 0.5f, 0.01f);
  EXPECT_FLOAT_EQ(weather::droughtLevel(seed, dateOf(25)), 1.0f);
  EXPECT_NEAR(weather::droughtLevel(seed, dateOf(29, 12.0f)), 0.5f, 0.01f);
  EXPECT_FLOAT_EQ(weather::droughtLevel(seed, dateOf(30)), 0.0f);
  // The edge goes first, the deepest shallows last, deep water never.
  EXPECT_TRUE(weather::driesOut(255, 0.01f));
  EXPECT_FALSE(weather::driesOut(1, 0.9f));
  EXPECT_TRUE(weather::driesOut(1, 1.0f));
  EXPECT_FALSE(weather::driesOut(0, 1.0f));
  EXPECT_FALSE(weather::driesOut(255, 0.0f));
}

TEST_F(WeatherTest, HeatAndBlizzardsMoveTheThermometerExceptWhereSheltered) {
  using weather::celsiusShift;
  uint32_t seed = 1;
  while (weather::droughtIn(seed, 1))
    ++seed;
  Calendar cal;
  toEvent(cal, seed, 1); // a heatwave
  EXPECT_NEAR(celsiusShift(seed, cal, Biome::FOREST), 0.0f, 0.01f) << "it fades in";
  cal.ticks += 4 * kMinute;
  EXPECT_FLOAT_EQ(celsiusShift(seed, cal, Biome::FOREST), 10.0f);
  EXPECT_FLOAT_EQ(celsiusShift(seed, cal, Biome::COASTAL), 10.0f);
  EXPECT_FLOAT_EQ(celsiusShift(seed, cal, Biome::MOUNTAIN), 2.5f);
  toEvent(cal, seed, 3); // a blizzard
  cal.ticks += 4 * kMinute;
  EXPECT_FLOAT_EQ(celsiusShift(seed, cal, Biome::FOREST), -12.0f);
  EXPECT_FLOAT_EQ(celsiusShift(seed, cal, Biome::MOUNTAIN), -12.0f);
  EXPECT_FLOAT_EQ(celsiusShift(seed, cal, Biome::COASTAL), -3.0f);
  while (!weather::droughtIn(seed, 1))
    ++seed;
  cal.setDay(25, 12.0f);
  if (!weather::at(seed, cal).active()) {
    EXPECT_FLOAT_EQ(celsiusShift(seed, cal, Biome::FOREST), 4.0f);
  }
}

// --- What the season does to an entrance ------------------------------------

TEST_F(WeatherTest, SnowAndStormsShutHatchesAndVentsOnly) {
  ::Run run(3); // its first hatch stands in winter's snow
  const Climate &climate = run.overworld().climate();
  Entrance cold{EntranceType::HATCH, 0, 0};
  cold.temperature = 0.0f;
  Entrance low{EntranceType::VENT, 0, 0};
  low.byWater = true;
  auto shut = [&](const Entrance &e, int day, float flood = 0.0f) {
    return entrances::shutBy(e, climate, dateOf(day), 0.0f, flood);
  };
  EXPECT_EQ(shut(cold, 60), Shut::SNOW);
  EXPECT_EQ(shut(cold, 20), Shut::NO); // midsummer
  EXPECT_EQ(shut(low, 60), Shut::NO);
  EXPECT_EQ(shut(low, 72), Shut::NO) << "spring alone does not flood";
  EXPECT_EQ(shut(low, 72, 0.4f), Shut::NO);
  EXPECT_EQ(shut(low, 72, 1.0f), Shut::FLOOD);
  EXPECT_EQ(shut(low, 42, 1.0f), Shut::FLOOD);
  low.byWater = false; // high ground
  EXPECT_EQ(shut(low, 42, 1.0f), Shut::NO);
  low.byWater = true;
  cold.ground = Biome::WETLAND; // never holds snow
  EXPECT_EQ(shut(cold, 60), Shut::NO);
  for (EntranceType t : {EntranceType::LIFT, EntranceType::SINKHOLE}) {
    cold.type = low.type = t;
    cold.ground = Biome::MOUNTAIN;
    EXPECT_EQ(shut(cold, 60), Shut::NO);
    EXPECT_EQ(shut(low, 42, 1.0f), Shut::NO);
  }
}

TEST_F(WeatherTest, OnlyStormsRaiseTheFloodAndItDrainsWithThem) {
  Calendar cal;
  for (int season = 0; season < 4; ++season) {
    toEvent(cal, 5, season);
    EXPECT_LT(weather::floodLevel(5, cal), 0.01f) << "it rises, not appears";
    cal.ticks += 4 * kMinute;
    EXPECT_FLOAT_EQ(weather::floodLevel(5, cal), season % 2 == 0 ? 1.0f : 0.0f);
    cal.ticks += 10 * kMinute; // past the longest storm
    EXPECT_FLOAT_EQ(weather::floodLevel(5, cal), 0.0f);
  }
}

TEST_F(WeatherTest, WinterBuriesAHatchAndTakesItsStick) {
  ::Run run(3);
  Entrance &hatch = run.overworld().entrances()[2];
  ASSERT_EQ(hatch.type, EntranceType::HATCH);
  auto toDay = [&run](int day) {
    run.calendar.setDay(day, 12.0f);
    run.advance();
  };
  Player &p = run.player;
  p.addItem(ItemType::STICK);
  p.addItem(ItemType::STICK);
  toDay(12);
  ASSERT_EQ(tryFromAbove(hatch, p, true), TryResult::OPENED);
  toDay(60);
  EXPECT_EQ(hatch.shut, Shut::SNOW);
  EXPECT_FALSE(hatch.opened);
  EXPECT_EQ(tryFromAbove(hatch, p, true), TryResult::BURIED);
  EXPECT_TRUE(p.hasIngredient(ItemType::STICK)) << "a refused try is free";
  toDay(90);
  EXPECT_EQ(hatch.shut, Shut::NO);
  EXPECT_FALSE(hatch.opened) << "it needs a new stick after the thaw";
  p.vitals() = Vitals{};
  EXPECT_EQ(tryFromAbove(hatch, p, true), TryResult::OPENED);
}

TEST_F(WeatherTest, AnOpenedVentStillHasToBePushedWhileShut) {
  std::mt19937 roll(1);
  Player p({0, 0});
  Entrance vent{EntranceType::VENT, 0, 0};
  vent.opened = true;
  vent.shut = Shut::FLOOD;
  EXPECT_EQ(tryFromAbove(vent, p, true), TryResult::FLOODED);
  EXPECT_EQ(tryFromBelow(vent, p, 0, roll), TryResult::NEEDS_SCREWDRIVER);
  p.addItem(ItemType::SCREWDRIVER);
  tryFromBelow(vent, p, 0, roll);
  EXPECT_FLOAT_EQ(p.vitals().health, 1.0f - Vitals::kPushDamage);
  vent.shut = Shut::NO; // drained: still unscrewed
  EXPECT_EQ(tryFromAbove(vent, p, true), TryResult::GO_IN);
}

// --- Drought ----------------------------------------------------------------

TEST_F(WeatherTest, ADroughtBaresAnEntranceThatTheLakeTakesBack) {
  ::Run run(5); // the drought of its second summer exposes a vent
  Overworld &w = run.overworld();
  const size_t before = w.entrances().size();
  const size_t rooms = run.underworld().landings().size();
  auto toDay = [&run](int day) {
    run.calendar.setDay(day, 12.0f);
    run.advance();
  };
  toDay(99);
  ASSERT_EQ(w.entrances().size(), before);
  toDay(101);
  run.advance();
  ASSERT_EQ(w.entrances().size(), before + 1) << "once per drought";
  const Entrance e = w.entrances().back();
  EXPECT_EQ(run.underworld().landings().size(), rooms + 1);
  EXPECT_TRUE(e.lakeBed);
  EXPECT_EQ(e.shut, Shut::NO);
  const Footprint f = footprintOf(e.type);
  for (int y = e.y; y < e.y + f.h; ++y)
    for (int x = e.x; x < e.x + f.w; ++x) {
      EXPECT_EQ(w.biomeAt(x, y), Biome::LAKE);
      EXPECT_TRUE(w.dryBedAt(x, y));
      EXPECT_TRUE(w.isSolid(x, y));
    }
  EXPECT_EQ(w.entranceNear(e.arriveX(), e.arriveY(), 2), (int)before);

  toDay(112); // autumn: the lake is back
  EXPECT_TRUE(w.entrances().back().underwater());
  EXPECT_FALSE(w.dryBedAt(e.x, e.y));
  EXPECT_FALSE(w.isSolid(e.x, e.y));
  EXPECT_EQ(w.entranceNear(e.arriveX(), e.arriveY(), 2), -1);
}

TEST_F(WeatherTest, AboutHalfTheDroughtsBareNothing) {
  ::Run run(5);
  int bared = 0;
  for (int season = 1; season <= 4 * 60; season += 4) {
    Entrance e{};
    bared += entrances::exposeOnLakeBed(run.overworld().island(),
                                        run.overworld().entrances(), season, e);
  }
  EXPECT_NEAR(bared / 60.0, 0.45, 0.2);
}

// --- Below ------------------------------------------------------------------

TEST_F(WeatherTest, SeasonsRunThreeTimesAsFastBelowButNotInAStorm) {
  ::Run run(1);
  run.calendar.setDay(12, 12.0f);
  const Calendar start = run.calendar;
  for (int i = 0; i < 600; ++i)
    run.advance(1, true);
  EXPECT_EQ(run.calendar.ticks - start.ticks, 600);
  EXPECT_EQ(run.calendar.seasonTicks() - start.seasonTicks(), 1800);
  run.advance(600, false);
  EXPECT_EQ(run.calendar.driftTicks, 1200);

  // A storm lasts its real minutes below as well.
  toEvent(run.calendar, 1, 2);
  run.calendar.ticks -= 30;
  int stormy = 0;
  for (int i = 0; i < 14 * kMinute; ++i) {
    run.advance(1, true);
    stormy += weather::at(1, run.calendar).active();
  }
  EXPECT_NEAR(stormy, (double)weather::eventOf(1, 2).length, 3);
}

// Goes down a hatch at the start of a storm and stays `minutes`. Did the
// stick go?
bool snappedAfter(::Run &run, int entrance, double minutes, bool inStorm) {
  Entrance &hatch = run.overworld().entrances()[entrance];
  run.calendar = Calendar{};
  toEvent(run.calendar, run.seed, 2);
  if (!inStorm)
    run.calendar.ticks -= kDay / 4;
  hatch.opened = true;
  run.wentDown(entrance);
  run.advance((int)(minutes * kMinute), true);
  run.advance(1, true);
  return !hatch.opened;
}

TEST_F(WeatherTest, AStickSnapsOneTimeInTenAfterFiveStormyMinutes) {
  ::Run run(1); // none of its hatches are ever snowed or flooded
  int i = 0;
  while (run.overworld().entrances()[i].type != EntranceType::HATCH)
    ++i;
  int snapped = 0, early = 0, calm = 0;
  for (int n = 0; n < 1500; ++n) {
    snapped += snappedAfter(run, i, 5.0, true);
    early += snappedAfter(run, i, 4.9, true);
    calm += snappedAfter(run, i, 5.0, false);
  }
  EXPECT_NEAR(snapped / 1500.0, 0.10, 0.03);
  EXPECT_EQ(early, 0);
  EXPECT_EQ(calm, 0);
}
