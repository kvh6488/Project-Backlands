#include "audio/sound_player.hpp"
#include "core/render_settings.hpp"
#include "entities/mobs.hpp"
#include "items/crafting_system.hpp"
#include "items/item_database.hpp"
#include "states/run.hpp"
#include "states/state_common.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <map>
#include <set>

// The rules of a fight: who lives where, who follows whom, what a blow does.

namespace {

constexpr float kDt = 1.0f / 60.0f;

class MobTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() {
    ItemDatabase::init();
    CraftingSystem::init();
  }
  static ::Run &run() { // one maze for the lot; generation is the slow part
    static ::Run r(1);
    return r;
  }
  static const Maze &maze() { return run().underworld().maze(); }
  static Vector2 middle(int x, int y) {
    return {(x + 0.5f) * grid::CELL, (y + 0.5f) * grid::CELL};
  }

  // A door with open floor on both sides: the room cell and the corridor cell.
  // `radiated` picks which kind of room.
  static bool findDoor(bool radiated, int &rx, int &ry, int &cx, int &cy) {
    const Maze &m = maze();
    for (int y = 1; y < m.getHeight() - 1; ++y)
      for (int x = 1; x < m.getWidth() - 1; ++x) {
        if (m.getCell(x, y) != Maze::CELL_ROOM || m.isSolid(x, y) ||
            (m.getRadiationLevel(x, y) > 0) != radiated)
          continue;
        constexpr int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
        for (int d = 0; d < 4; ++d) {
          // Straight on into the corridor, and two cells back into the room.
          const int ox = x + dx[d], oy = y + dy[d];
          if (m.getCell(ox, oy) == Maze::CELL_CORRIDOR && !m.isSolid(ox, oy) &&
              m.getCell(x - 2 * dx[d], y - 2 * dy[d]) == Maze::CELL_ROOM &&
              !m.isSolid(x - dx[d], y - dy[d]) && !m.isSolid(x - 2 * dx[d], y - 2 * dy[d])) {
            rx = x; ry = y; cx = ox; cy = oy;
            return true;
          }
        }
      }
    return false;
  }
  // A mob system over that maze with nobody in it.
  static Mobs empty(Player &p) {
    Mobs mobs;
    mobs.update(kDt, run().underworld(), 1, p); // fills
    mobs.clear();
    return mobs;
  }
};

TEST_F(MobTest, EachFamilyKeepsToItsOwnRoomsAndLandingsAreEmpty) {
  Mobs mobs;
  mobs.populate(run().underworld(), 1);
  ASSERT_GT(mobs.all().size(), 50u);
  int giants = 0, hooded = 0;
  for (const Mob &m : mobs.all()) {
    const int x = maze().toGridX(m.body.pos.x), y = maze().toGridY(m.body.pos.y);
    EXPECT_EQ(maze().getCell(x, y), Maze::CELL_ROOM);
    EXPECT_FALSE(maze().isSolid(x, y));
    EXPECT_EQ(maze().getRadiationLevel(x, y) > 0, isDark(m.type)) << mobDef(m.type).id;
    giants += m.type == MobType::PALE_GIANT;
    hooded += m.type == MobType::HOODED_ONE;
  }
  EXPECT_GE(giants, 1);
  EXPECT_GE(hooded, 1);
  // Nobody within sight of anywhere he can arrive.
  std::vector<Vector2> arrivals{run().underworld().spawnPosition()};
  for (const Landing &l : run().underworld().landings())
    arrivals.push_back(middle(l.x, l.y));
  for (Vector2 at : arrivals) {
    Player p(at, AreaState::ROOM);
    Mobs quiet;
    for (int i = 0; i < 60; ++i)
      quiet.update(kDt, run().underworld(), 1, p);
    for (const Mob &m : quiet.all())
      EXPECT_FALSE(m.awake());
  }
}

TEST_F(MobTest, TheSameSeedFillsTheMazeTheSameWay) {
  Mobs a, b;
  a.populate(run().underworld(), 7);
  b.populate(run().underworld(), 7);
  ASSERT_EQ(a.all().size(), b.all().size());
  for (size_t i = 0; i < a.all().size(); ++i) {
    EXPECT_EQ(a.all()[i].type, b.all()[i].type);
    EXPECT_EQ(a.all()[i].body.pos.x, b.all()[i].body.pos.x);
  }
}

// He goes in unarmed, so running has to work: a walk leaves the bones on foot
// behind, and a sprint anything at all.
TEST_F(MobTest, HeCanOutrunThemAll) {
  for (int t = 0; t < (int)MobType::COUNT; ++t) {
    const MobDef &def = mobDef((MobType)t);
    EXPECT_LT(def.speed, 205.0f) << def.id;
    if (!isDark((MobType)t) && def.attack != Attack::DIVE) {
      EXPECT_LT(def.speed, 130.0f) << def.id;
    }
    if (def.attack == Attack::DIVE) {
      EXPECT_GT(def.speed, 130.0f) << def.id << " should be faster than his walk";
    }
  }
}

TEST_F(MobTest, TheBatReachesOneSideOfTheArcBeforeTheOther) {
  EXPECT_LT(Swing::angle(Swing::kWindup), -Swing::kArc / 2.0f) << "drawn back first";
  float last = Swing::angle(Swing::kWindup);
  for (float t = Swing::kWindup + kDt; t < Swing::kLength; t += kDt) {
    EXPECT_GE(Swing::angle(t), last);
    last = Swing::angle(t);
  }
  EXPECT_GT(last, Swing::kArc / 2.0f) << "and carried past the end";
}

// Every cue the rules can leave has a file to answer it.
TEST_F(MobTest, EverySoundExists) {
  std::set<std::string> have;
  FilePathList files = LoadDirectoryFiles("assets/sounds");
  for (unsigned i = 0; i < files.count; ++i)
    have.insert(SoundPlayer::cueOf(GetFileNameWithoutExt(files.paths[i])));
  UnloadDirectoryFiles(files);
  std::set<std::string> need = {"bat_swing", "bat_thud",    "bat_crack",  "bat_kill",
                                "boss_kill", "player_hurt", "player_die", "player_eat", "slam_thud",
                                "slam_rubble", "bolt_burst", "hooded_summon"};
  for (int t = 0; t < (int)MobType::COUNT; ++t)
    for (const char *what : {"notice", "prowl", "attack", "hurt", "die"})
      need.insert(std::string(mobDef((MobType)t).voice) + "_" + what);
  for (const std::string &cue : need)
    EXPECT_TRUE(have.count(cue)) << cue;
}

TEST_F(MobTest, SoundsAreTrimmedAndLevelled) {
  EXPECT_EQ(SoundPlayer::cueOf("bones_die_2"), "bones_die");
  EXPECT_EQ(SoundPlayer::cueOf("notes"), "");
  EXPECT_EQ(SoundPlayer::cueOf("bones_die"), "");
  // A tenth of a second of silence, then a quiet square wave.
  std::vector<short> samples(8820, 0);
  for (size_t i = 4410; i < samples.size(); ++i)
    samples[i] = i / 50 % 2 ? 3277 : -3277; // a tenth of full scale
  const SoundPlayer::Level level = SoundPlayer::levelOf(samples.data(), 8820, 44100);
  EXPECT_EQ(level.start, 4410);
  EXPECT_NEAR(level.gain, 3.0f, 0.05f);
  EXPECT_GT(SoundPlayer::nearness({50, 0}), SoundPlayer::nearness({400, 0}));
}

TEST_F(MobTest, BoltsHitHimAndStopAtWalls) {
  int rx, ry, cx, cy;
  ASSERT_TRUE(findDoor(true, rx, ry, cx, cy));
  Player p(middle(rx, ry), AreaState::ROOM);
  Mobs mobs = empty(p);
  mobs.add(MobType::HOODED_ONE, middle(2 * rx - cx, 2 * ry - cy), AreaState::ROOM);
  int thrown = 0;
  float least = 1.0f;
  for (int i = 0; i < 60 * 12; ++i) {
    mobs.update(kDt, run().underworld(), 1, p);
    thrown = std::max(thrown, (int)mobs.bolts().size());
    least = std::min(least, p.vitals().health);
    p.vitals().health = 1.0f;
    for (const Bolt &b : mobs.bolts())
      EXPECT_NE(maze().getCell(maze().toGridX(b.pos.x), maze().toGridY(b.pos.y)),
                Maze::CELL_WALL);
    for (const Mob &m : mobs.all()) {
      EXPECT_TRUE(!m.summoned || m.type == MobType::SHRIEKER);
    }
  }
  EXPECT_GE(thrown, 1);
  EXPECT_LT(least, 1.0f);
}

TEST_F(MobTest, HealingTakesHalfASecondAndTiesHisHands) {
  Player p(run().underworld().spawnPosition(), AreaState::ROOM);
  p.addItem(ItemType::MUSHROOM);
  p.wield(ItemType::BAT);
  auto wait = [&](int ticks) {
    for (int i = 0; i < ticks; ++i)
      p.update(run().underworld().maze(), kDt, InputState{});
  };
  p.consumeItem(0);
  EXPECT_LT(p.healing(), 0.0f) << "not worth it on a full bar";
  p.vitals().health = 0.5f;
  p.consumeItem(0);
  wait(20);
  EXPECT_FLOAT_EQ(p.vitals().health, 0.5f);
  EXPECT_FALSE(p.startSwing({1, 0}));
  wait(15);
  EXPECT_FLOAT_EQ(p.vitals().health, 0.5f + Vitals::kMushroomHeal);
  EXPECT_FALSE(p.hasIngredient(ItemType::MUSHROOM));
  EXPECT_TRUE(p.startSwing({1, 0}));
}

TEST_F(MobTest, OnlyTheSelectedWeaponIsInHisHand) {
  Player p({0, 0});
  p.addItem(ItemType::BAT);
  p.addItem(ItemType::MUSHROOM);
  UIManager ui(1280, 720);
  InputState click;
  click.mouseLeftPressed = true;
  float kept = 0.0f;
  ui.setActiveHotbarSlot(1);
  fight(p, ui, click, {50, 0}, true, kDt, kept);
  EXPECT_EQ(p.wielded(), ItemType::NONE);
  EXPECT_FALSE(p.swing().showing());
  ui.setActiveHotbarSlot(0);
  fight(p, ui, click, {50, 0}, true, kDt, kept);
  EXPECT_EQ(p.wielded(), ItemType::BAT);
  EXPECT_TRUE(p.swing().showing());
}

TEST_F(MobTest, TheWheelGoesRoundTheHotbar) {
  UIManager ui(1280, 720);
  auto scroll = [&](int by) {
    InputState in;
    in.wheel = by;
    ui.handleSlotNavigation(in);
    return ui.getActiveHotbarSlot();
  };
  ui.setActiveHotbarSlot(0);
  EXPECT_EQ(scroll(1), 1);
  EXPECT_EQ(scroll(-1), 0);
  EXPECT_EQ(scroll(-1), 4);
  EXPECT_EQ(scroll(1), 0);
  EXPECT_EQ(scroll(-7), 3) << "a hard flick";
}

TEST_F(MobTest, TheMusicAnswersWhatIsThere) {
  MusicMix mix;
  auto listen = [&](Mood mood, float seconds) {
    for (float t = 0.0f; t < seconds; t += kDt)
      mix.update(kDt, mood);
  };
  Mood quiet;
  quiet.below = true;
  listen(quiet, 5.0f);
  EXPECT_FLOAT_EQ(mix.level(MusicMix::BUZZ), 1.0f);
  EXPECT_FLOAT_EQ(mix.level(MusicMix::BONES), 0.0f);

  Mood bones = quiet;
  bones.bones = 3;
  listen(bones, 4.0f);
  EXPECT_FLOAT_EQ(mix.level(MusicMix::BONES), 1.0f);
  EXPECT_FLOAT_EQ(mix.level(MusicMix::DARK), 0.0f);

  Mood radiated = quiet;
  radiated.radiated = true;
  listen(radiated, 10.0f);
  const float early = mix.level(MusicMix::RADIATION);
  EXPECT_LT(early, 0.1f) << "it creeps up";
  listen(radiated, MusicMix::kCreep);
  EXPECT_FLOAT_EQ(mix.level(MusicMix::RADIATION), 1.0f);

  Mood group = radiated;
  group.darks = 1;
  listen(group, 2.0f);
  EXPECT_FLOAT_EQ(mix.level(MusicMix::DARK), 0.0f) << "one is not a group";
  group.darks = 4;
  group.flicker = 1.0f;
  listen(group, 2.0f);
  EXPECT_FLOAT_EQ(mix.level(MusicMix::DARK), 1.0f);
  EXPECT_GT(mix.level(MusicMix::STATIC), 0.9f) << "the static lies over it";
  EXPECT_LT(mix.level(MusicMix::RADIATION), 0.5f) << "and the drone goes under";

  listen(Mood{}, 15.0f); // dead, or gone
  for (int i = 0; i < MusicMix::LAYERS; ++i)
    EXPECT_NEAR(mix.level((MusicMix::Layer)i), 0.0f, 0.001f) << MusicMix::kNames[i];
}

TEST_F(MobTest, RefillGivesMushroomsButNotEndlessly) {
  Player p({0, 0});
  giveKit(p);
  giveKit(p);
  EXPECT_TRUE(p.hasIngredient(ItemType::MUSHROOM, 5));
  EXPECT_FALSE(p.hasIngredient(ItemType::MUSHROOM, 6));
}

TEST_F(MobTest, ADoorSavesHimFromBonesButNotFromTheDark) {
  int rx, ry, cx, cy;
  ASSERT_TRUE(findDoor(false, rx, ry, cx, cy));
  const Vector2 inside = middle(2 * rx - cx, 2 * ry - cy);
  for (MobType type : {MobType::SHAMBLER, MobType::HUNTER}) {
    Player p(middle(rx, ry), AreaState::ROOM);
    Mobs mobs = empty(p);
    mobs.add(type, inside, AreaState::ROOM).state = MobState::CHASE;
    p.teleport(middle(cx, cy), AreaState::CORRIDOR);
    for (int i = 0; i < 60 * 3; ++i)
      mobs.update(kDt, run().underworld(), 1, p);
    ASSERT_EQ(mobs.all().size(), 1u);
    const Mob &m = mobs.all()[0];
    if (type == MobType::SHAMBLER) {
      EXPECT_EQ(m.body.area, AreaState::ROOM);
      EXPECT_FALSE(m.awake());
      EXPECT_FLOAT_EQ(p.vitals().health, 1.0f);
    } else {
      EXPECT_EQ(m.body.area, AreaState::CORRIDOR);
      EXPECT_LT(p.vitals().health, 1.0f);
    }
  }
}

TEST_F(MobTest, OneSwingHitsEachMobInItsArcOnceAndNoneBehind) {
  int rx, ry, cx, cy;
  ASSERT_TRUE(findDoor(false, rx, ry, cx, cy));
  Player p(middle(rx, ry), AreaState::ROOM);
  Mobs mobs = empty(p);
  const Vector2 in = {(float)(rx - cx), (float)(ry - cy)}; // into the room
  p.teleport({p.getPosition().x + in.x * grid::CELL, p.getPosition().y + in.y * grid::CELL},
             AreaState::ROOM);
  const Vector2 at = p.getPosition();
  mobs.add(MobType::BITER, {at.x + in.x * 26, at.y + in.y * 26}, AreaState::ROOM);
  mobs.add(MobType::BITER, {at.x - in.x * 26, at.y - in.y * 26}, AreaState::ROOM);

  EXPECT_FALSE(p.startSwing(in)) << "his hands are empty";
  p.wield(ItemType::BAT);
  ASSERT_TRUE(p.startSwing(in));
  EXPECT_FALSE(p.startSwing(in)) << "one at a time";
  InputState still;
  for (int i = 0; i < 18; ++i) {
    p.update(run().underworld().maze(), kDt, still);
    mobs.update(kDt, run().underworld(), 1, p);
  }
  ASSERT_EQ(mobs.all().size(), 2u);
  EXPECT_FLOAT_EQ(mobs.all()[0].health, mobDef(MobType::BITER).health - 1.0f);
  EXPECT_FLOAT_EQ(mobs.all()[1].health, mobDef(MobType::BITER).health);
}

TEST_F(MobTest, AKillIsCountedAndTheBodyGoes) {
  int rx, ry, cx, cy;
  ASSERT_TRUE(findDoor(false, rx, ry, cx, cy));
  Player p(middle(rx, ry), AreaState::ROOM);
  Mobs mobs = empty(p);
  const Vector2 in = {(float)(rx - cx), (float)(ry - cy)};
  mobs.add(MobType::SHAMBLER, {p.getPosition().x + in.x * 26, p.getPosition().y + in.y * 26},
           AreaState::ROOM);
  p.wield(ItemType::BAT);
  p.startSwing(in);
  for (int i = 0; i < 60; ++i) {
    p.update(run().underworld().maze(), kDt, InputState{});
    mobs.update(kDt, run().underworld(), 1, p);
  }
  EXPECT_EQ(mobs.kills(), 1);
  EXPECT_TRUE(mobs.all().empty());
}

TEST_F(MobTest, ACrowdCannotLandEveryBlowAtOnce) {
  Player p({0, 0});
  EXPECT_TRUE(p.takeHit(0.1f, {0, 0}, "a test"));
  EXPECT_FALSE(p.takeHit(0.1f, {0, 0}, "another"));
  EXPECT_FLOAT_EQ(p.vitals().health, 0.9f);
  EXPECT_STREQ(p.lastHarm(), "a test");
}

TEST_F(MobTest, TheHoodedOneNeverHasMoreThanItsShareOut) {
  int rx, ry, cx, cy;
  ASSERT_TRUE(findDoor(true, rx, ry, cx, cy));
  Player p(middle(rx, ry), AreaState::ROOM);
  Mobs mobs = empty(p);
  mobs.add(MobType::HOODED_ONE, middle(2 * rx - cx, 2 * ry - cy), AreaState::ROOM);
  size_t most = 0;
  for (int i = 0; i < 60 * 40; ++i) {
    p.vitals().health = 1.0f;
    mobs.update(kDt, run().underworld(), 1, p);
    most = std::max(most, mobs.all().size());
  }
  EXPECT_GT(most, 1u);
  EXPECT_LE(most, 1u + Mobs::kMaxSummoned);
}

TEST_F(MobTest, ClearedRoomsStayClearUntilTheMazeShifts) {
  ::Run r(3);
  Player p(r.underworld().spawnPosition(), AreaState::ROOM);
  Mobs mobs;
  mobs.update(kDt, r.underworld(), 3, p);
  ASSERT_FALSE(mobs.all().empty());
  mobs.clear();
  mobs.update(kDt, r.underworld(), 3, p);
  EXPECT_TRUE(mobs.all().empty());
  r.underworld().shiftZones();
  mobs.update(kDt, r.underworld(), 3, p);
  EXPECT_FALSE(mobs.all().empty());
}

TEST_F(MobTest, ThereIsAlwaysABatNearEveryWayIn) {
  ::Run r(5);
  Underworld &below = r.underworld();
  auto bats = [&] {
    int n = 0;
    for (int y = 0; y < below.maze().getHeight(); ++y)
      for (int x = 0; x < below.maze().getWidth(); ++x)
        if (below.maze().getItem(x, y) == ItemType::CUPBOARD)
          for (const InventorySlot &s : below.maze().getCupboardInventory(x, y))
            n += s.type == ItemType::BAT;
    return n;
  };
  ASSERT_EQ(bats(), 0);
  const Landing l = below.landings()[0];
  below.leaveBatNear(l.x, l.y);
  EXPECT_EQ(bats(), 1);
  below.leaveBatNear(l.x, l.y);
  EXPECT_EQ(bats(), 1) << "coming back for the same one";
}

// E does the thing in front of him before the thing at his feet before a door.
TEST_F(MobTest, TheActionKeyDoesOneThing) {
  int rx, ry, cx, cy;
  ASSERT_TRUE(findDoor(false, rx, ry, cx, cy));
  Player p(middle(rx, ry), AreaState::ROOM);
  InputState in;
  in.action = true;
  InputState out = resolveAction(in, false, p, maze());
  const bool item = p.canPickUp(maze());
  EXPECT_EQ(out.pickup, item);
  EXPECT_EQ(out.door1 || out.door2, !item);
  out = resolveAction(in, true, p, maze());
  EXPECT_TRUE(out.interact);
  EXPECT_FALSE(out.pickup || out.door1 || out.door2);
}

} // namespace
