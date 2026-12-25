#pragma once

#include "audio/music_mix.hpp"
#include "audio/sound_cue.hpp"
#include "entities/body.hpp"
#include "entities/player.hpp"
#include "world/flow_field.hpp"
#include "world/underworld.hpp"
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

// ============================================================================
// Mobs — what lives in the maze, and how it hunts
// ============================================================================
// Two families with one rule each:
//   BONE  lives in ordinary rooms. The whole room charges when the player
//         walks in and forgets him when he leaves: a door saves you.
//   DARK  lives in radiated rooms, and opens doors. It follows him down the
//         corridors until it loses him.
//
// EACH MOB IS A STATE MACHINE (MobState) with one timer:
//
//   IDLE -> NOTICE -> CHASE -> WINDUP -> STRIKE -> RECOVER -> CHASE ...
//                       ^________ HURT (knocked out of whatever it did)
//
// WINDUP is the fairness of it: every attack is shown before it can land. What
// WINDUP, STRIKE and RECOVER mean is the mob's Attack - a bite, a leap, a dive,
// a slam, a summoning. Everything else about a type is a row of numbers in
// mobDef (the type object pattern), so a new mob is a row and a sheet.
//
// STEERING. In plain sight a mob walks straight at the player; otherwise it
// walks down the one FlowField they all share. Mobs then push each other
// apart, so a crowd surrounds him instead of standing on one spot. That is
// O(k^2) in the k mobs awake, a few dozen at most.
//
// THE HOODED ONE keeps its distance and takes turns: it calls up a flight of
// shriekers, then throws two volleys of bolts, then calls again. Bolts are
// slower than a sprint and fly straight, so they are walked round.
//
// WHO IS WHERE is decided room by room when the maze is built, and again only
// when it shifts. So a cleared room stays clear until then.
// ============================================================================
enum class MobType : uint8_t { // in the order of assets/mobs.png
  SHAMBLER, BITER, GNASHER, WRAITH, SKELETON, PALE_GIANT, // bone
  STALKER, HUNTER, BRUTE, SHRIEKER, HOODED_ONE,           // dark
  COUNT
};
enum class Attack : uint8_t { BITE, LEAP, DIVE, SLAM, SUMMON };
enum class MobState : uint8_t { IDLE, NOTICE, CHASE, WINDUP, STRIKE, RECOVER, HURT, DYING };

inline const char *mobStateId(MobState s) {
  constexpr const char *kIds[] = {"IDLE",   "NOTICE",  "CHASE", "WINDUP",
                                  "STRIKE", "RECOVER", "HURT",  "DYING"};
  return kIds[(int)s];
}

struct MobDef {
  const char *id;    // telemetry
  const char *name;  // the death screen: "Killed by a ..."
  Attack attack;
  float health;      // in bat hits
  float speed;       // px a second; the player walks at 130, sprints at 205.
                     // A bone on foot is slower than his walk, since he comes
                     // in unarmed; a flyer is faster, but not than his sprint
  float damage;      // share of the player's health
  float radius;      // px
  float weight;      // 0 is knocked about freely, 1 not at all
  float windup, strike, recover; // seconds
  const char *voice; // the first half of its cues: "bones" + "_notice"
  float pitch;       // of that voice, so that kinds sharing one differ
};
const MobDef &mobDef(MobType t);
constexpr bool isDark(MobType t) { return t >= MobType::STALKER; }
constexpr bool isBoss(MobType t) {
  return t == MobType::PALE_GIANT || t == MobType::HOODED_ONE;
}

struct Mob {
  MobType type;
  Body body;
  float health;
  MobState state = MobState::IDLE;
  float timer = 0.0f;  // seconds left in the state, or until an idle one ambles
  float clock = 0.0f;  // for animation and circling; starts at random
  float rest = 0.0f;   // before it may attack again
  Vector2 aim{0, 0};   // unit: which way it attacks, or ambles
  Vector2 shove{0, 0}; // px/s, from a blow
  float flash = 0.0f;  // white, for this long
  float atDoor = 0.0f; // how long it has been at the door
  float lost = 0.0f;   // how long the player has been out of reach
  int struckBy = -1;   // the Swing::id that last hit it
  bool facesLeft = false;
  bool moving = false;
  bool landed = false;   // this strike has hit him already
  bool summoned = false;
  bool casting = false;  // the hooded one: this attack is bolts, not a summoning
  int turns = 0;         // and how many attacks it has made

  bool awake() const { return state != MobState::IDLE && state != MobState::DYING; }
};

// How long its present attack is shown before it lands.
inline float windupOf(const Mob &mob) {
  constexpr float kCast = 0.65f;
  return mob.casting ? kCast : mobDef(mob.type).windup;
}

// Something thrown. It flies straight until it meets him, a wall or a door.
struct Bolt {
  static constexpr float kSpeed = 185.0f, kRadius = 7.0f, kDamage = 0.10f;
  Vector2 pos, vel;
  AreaState area;
  float life = 3.0f;
};

// Something the screen should answer: sparks, a shake, a moment's stillness.
struct Impact {
  enum class Kind : uint8_t { HIT, KILL, BOSS_KILL, PLAYER_HURT, SLAM, BOLT } kind;
  Vector2 pos;
  Vector2 dir;
};

class Mobs {
public:
  static constexpr float kSlamReach = 78.0f; // px, the pale giant's circle
  static constexpr int kSummonAtOnce = 3, kMaxSummoned = 9;

  // Fills the maze's rooms. Rooms with a landing or the maze's own spawn stay
  // empty. Same seed and shift count, same mobs.
  void populate(const Underworld &below, uint32_t seed);

  // One tick. Refills first if the maze has shifted since the last one.
  void update(float dt, const Underworld &below, uint32_t seed, Player &player);

  const std::vector<Mob> &all() const { return m_mobs; }
  std::vector<Impact> takeImpacts() { return std::exchange(m_impacts, {}); }
  const std::vector<Bolt> &bolts() const { return m_bolts; }
  // What they said this tick, heard from where the player is.
  std::vector<SoundCue> takeSounds() { return std::exchange(m_sounds, {}); }
  // Adds up who is after him, within earshot, for the music.
  void tell(const Maze &maze, const Player &player, Mood &mood) const;
  // Everything this run has killed.
  int kills() const { return m_kills; }
  int bossKills() const { return m_bossKills; }

  // From `from` to the nearest copy of `to` on the torus.
  static Vector2 between(const Maze &maze, Vector2 from, Vector2 to);

  // Debug and tests.
  Mob &add(MobType type, Vector2 pos, AreaState area);
  void clear() {
    m_mobs.clear();
    m_bolts.clear();
  }

private:
  struct Sight { // the player, from one mob
    Vector2 dir{0, 1};
    float dist = 0.0f;
    bool sameSide = false; // same room, or both in the corridors
    bool clear = false;    // and nothing in between
  };
  Sight look(const Maze &maze, const Mob &mob, const Player &player) const;
  void labelRooms(const Underworld &below);
  int roomAt(const Maze &maze, Vector2 pos) const;
  bool lineClear(const Maze &maze, const Mob &mob, Vector2 to) const;

  void takeSwing(const Maze &maze, Player &player);
  void think(float dt, const Maze &maze, Mob &mob, Player &player);
  void chase(float dt, const Maze &maze, Mob &mob, const Sight &sight);
  void walkField(float dt, const Maze &maze, Mob &mob);
  void strike(const Maze &maze, Mob &mob, const Sight &sight, Player &player, float dt);
  void hitPlayer(Mob &mob, const Sight &sight, Player &player, float damage, float shove);
  void summon(const Maze &maze, const Mob &by);
  int summonedAlive() const;
  void cast(const Mob &by);
  void updateBolts(float dt, const Maze &maze, Player &player);
  void say(const Maze &maze, const Mob &mob, const char *what);
  void spread(const Maze &maze);

  std::vector<Mob> m_mobs;
  std::vector<Mob> m_arriving; // summoned mid-update, added after it
  std::vector<Bolt> m_bolts;
  std::vector<Impact> m_impacts;
  std::vector<SoundCue> m_sounds;
  Vector2 m_ear{0, 0}; // where the player is
  FlowField m_field;
  int m_fieldX = -1, m_fieldY = -1;
  std::vector<int> m_room; // per cell: which room, or -1
  std::vector<bool> m_safe; // per room
  int m_playerRoom = -1;
  std::mt19937 m_rng;
  int m_filledAtShift = -1;
  int m_kills = 0, m_bossKills = 0;
};
