#include "entities/mobs.hpp"
#include "core/debug_log.hpp"
#include "core/rng.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr int kFieldReach = 45;        // cells of walking; past it he is lost
constexpr float kNoticeRange = 640.0f; // px, inside a room
constexpr float kHearRange = 220.0f;   // px, for one left waiting in a corridor
constexpr float kForget = 4.0f;        // seconds without a way to him
constexpr float kDoorDelay = 0.8f;     // a dark one takes this long at a door
constexpr float kAmble = 0.3f;         // of its speed, when idle
constexpr float kLeapSpeed = 340.0f, kDiveSpeed = 400.0f;
constexpr float kOrbit = 95.0f;        // px, a flyer's circle
constexpr float kKeepAway = 150.0f;    // px, the summoner's distance

// name, attack, health, speed, damage, radius, weight, windup/strike/recover,
// voice, pitch.
constexpr std::array<MobDef, (size_t)MobType::COUNT> kDefs = {{
    {"SHAMBLER", "a shambler", Attack::BITE, 1, 95, 0.08f, 9, 0.0f, 0.30f, 0.12f, 0.45f,
     "bones", 0.85f},
    {"BITER", "a biter", Attack::BITE, 2, 85, 0.08f, 9, 0.1f, 0.35f, 0.12f, 0.45f,
     "bones", 1.00f},
    {"GNASHER", "a gnasher", Attack::LEAP, 2, 90, 0.10f, 9, 0.1f, 0.50f, 0.32f, 0.70f,
     "bones", 0.92f},
    {"WRAITH", "a wraith", Attack::DIVE, 1, 175, 0.08f, 10, 0.0f, 0.30f, 0.45f, 0.35f,
     "flyer", 0.95f},
    {"SKELETON", "a skeleton", Attack::BITE, 1, 115, 0.06f, 9, 0.0f, 0.25f, 0.12f, 0.35f,
     "bones", 1.20f},
    {"PALE_GIANT", "the pale giant", Attack::SLAM, 24, 62, 0.25f, 15, 0.9f, 0.90f, 0.15f, 1.10f,
     "giant", 0.85f},
    {"STALKER", "a stalker", Attack::LEAP, 2, 110, 0.10f, 9, 0.1f, 0.45f, 0.32f, 0.60f,
     "dark", 1.12f},
    {"HUNTER", "a hunter", Attack::BITE, 2, 125, 0.08f, 9, 0.1f, 0.25f, 0.12f, 0.40f,
     "dark", 1.00f},
    {"BRUTE", "a brute", Attack::BITE, 4, 72, 0.16f, 11, 0.6f, 0.45f, 0.15f, 0.70f,
     "brute", 0.90f},
    {"SHRIEKER", "a shrieker", Attack::DIVE, 1, 190, 0.07f, 10, 0.0f, 0.28f, 0.45f, 0.30f,
     "flyer", 1.12f},
    {"HOODED_ONE", "the hooded one", Attack::SUMMON, 18, 78, 0.12f, 15, 0.8f, 1.10f, 0.10f, 0.60f,
     "hooded", 0.80f},
}};

float length(Vector2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }
Vector2 scaled(Vector2 v, float s) { return {v.x * s, v.y * s}; }

} // namespace

const MobDef &mobDef(MobType t) { return kDefs[(size_t)t]; }

Vector2 Mobs::between(const Maze &maze, Vector2 from, Vector2 to) {
  const float w = (float)maze.getWidth() * maze.getCellSize();
  const float h = (float)maze.getHeight() * maze.getCellSize();
  const float dx = to.x - from.x, dy = to.y - from.y;
  return {dx - w * std::round(dx / w), dy - h * std::round(dy / h)};
}

// ============================================================================
// populate - who lives in which room
// ============================================================================
// Rooms the generator merged count as one, so they are found by flood fill
// rather than taken from the generator's list. O(cells).
// ============================================================================
void Mobs::labelRooms(const Underworld &below) {
  const Maze &maze = below.maze();
  m_room.assign(maze.getWidth() * maze.getHeight(), -1);
  int count = 0;
  std::vector<std::pair<int, int>> open;
  for (int y = 0; y < maze.getHeight(); ++y)
    for (int x = 0; x < maze.getWidth(); ++x) {
      if (maze.getCell(x, y) != Maze::CELL_ROOM || m_room[maze.getIndex(x, y)] >= 0)
        continue;
      m_room[maze.getIndex(x, y)] = count;
      open.assign(1, {x, y});
      while (!open.empty()) {
        const auto [cx, cy] = open.back();
        open.pop_back();
        constexpr int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
        for (int i = 0; i < 4; ++i) {
          const int nx = maze.wrapX(cx + dx[i]), ny = maze.wrapY(cy + dy[i]);
          int &label = m_room[maze.getIndex(nx, ny)];
          if (label < 0 && maze.getCell(nx, ny) == Maze::CELL_ROOM) {
            label = count;
            open.push_back({nx, ny});
          }
        }
      }
      ++count;
    }
  m_safe.assign(count, false);
  auto keepSafe = [&](int room) {
    if (room >= 0)
      m_safe[room] = true;
  };
  keepSafe(roomAt(maze, below.spawnPosition()));
  for (const Landing &l : below.landings())
    keepSafe(m_room[maze.getIndex(l.x, l.y)]);
}

int Mobs::roomAt(const Maze &maze, Vector2 pos) const {
  return m_room.empty() ? -1
                        : m_room[maze.getIndex(maze.toGridX(pos.x), maze.toGridY(pos.y))];
}

Mob &Mobs::add(MobType type, Vector2 pos, AreaState area) {
  const MobDef &def = mobDef(type);
  Mob mob{};
  mob.type = type;
  mob.body.pos = pos;
  mob.body.radius = def.radius;
  mob.body.area = area;
  mob.body.flies = def.attack == Attack::DIVE;
  mob.health = def.health;
  mob.clock = (float)rng::range(m_rng, 0, 600) / 100.0f;
  m_mobs.push_back(mob);
  return m_mobs.back();
}

void Mobs::populate(const Underworld &below, uint32_t seed) {
  const Maze &maze = below.maze();
  m_filledAtShift = below.shiftCount();
  m_rng = rng::make(seed, rng::Stream::MOBS, (uint32_t)m_filledAtShift);
  clear();
  m_fieldX = -1;
  labelRooms(below);

  // Where one can stand: open floor, and not just inside a door.
  std::vector<std::vector<std::pair<int, int>>> cells(m_safe.size());
  std::vector<int> area(m_safe.size(), 0);
  std::vector<bool> radiated(m_safe.size(), false);
  for (int y = 0; y < maze.getHeight(); ++y)
    for (int x = 0; x < maze.getWidth(); ++x) {
      const int room = m_room[maze.getIndex(x, y)];
      if (room < 0)
        continue;
      ++area[room];
      if (maze.getRadiationLevel(x, y) > 0)
        radiated[room] = true;
      bool open = !maze.isSolid(x, y);
      for (int dy = -2; dy <= 2 && open; ++dy)
        for (int dx = -2; dx <= 2 && open; ++dx)
          open = maze.getCell(x + dx, y + dy) != Maze::CELL_CORRIDOR;
      if (open)
        cells[room].push_back({x, y});
    }

  auto place = [&](int room, MobType type) {
    if (cells[room].empty())
      return;
    const int pick = rng::range(m_rng, 0, (int)cells[room].size() - 1);
    const auto [x, y] = cells[room][pick];
    cells[room].erase(cells[room].begin() + pick);
    const float cell = (float)maze.getCellSize();
    add(type, {(x + 0.5f) * cell, (y + 0.5f) * cell}, AreaState::ROOM);
  };

  // A room is mostly one or two kinds of mob, so that rooms differ.
  constexpr MobType kBone[] = {MobType::SHAMBLER, MobType::BITER, MobType::GNASHER,
                               MobType::WRAITH, MobType::SKELETON};
  constexpr MobType kDark[] = {MobType::STALKER, MobType::HUNTER, MobType::BRUTE,
                               MobType::SHRIEKER};
  int biggest[2] = {-1, -1};
  bool boss[2] = {false, false};
  int filled = 0;
  for (int room = 0; room < (int)m_safe.size(); ++room) {
    if (m_safe[room] || cells[room].empty())
      continue;
    const bool dark = radiated[room];
    if (biggest[dark] < 0 || area[room] > area[biggest[dark]])
      biggest[dark] = room;
    if (rng::range(m_rng, 1, 100) > (dark ? 85 : 70))
      continue;
    ++filled;
    const int count = dark ? std::clamp(area[room] / 12, 2, 7)
                           : std::clamp(area[room] / 8, 3, 10);
    auto kind = [&] {
      return dark ? kDark[rng::range(m_rng, 0, 3)] : kBone[rng::range(m_rng, 0, 4)];
    };
    const MobType common = kind(), other = kind();
    for (int i = 0; i < count; ++i)
      place(room, rng::range(m_rng, 1, 3) < 3 ? common : other);
    if (area[room] >= 50 && rng::range(m_rng, 1, 100) <= 12) {
      place(room, dark ? MobType::HOODED_ONE : MobType::PALE_GIANT);
      boss[dark] = true;
    }
  }
  // There is always one of each to be found.
  for (int dark = 0; dark < 2; ++dark)
    if (!boss[dark] && biggest[dark] >= 0)
      place(biggest[dark], dark ? MobType::HOODED_ONE : MobType::PALE_GIANT);

  debuglog::log("MOBS", "%d mobs in %d of %d rooms", (int)m_mobs.size(), filled,
                (int)m_safe.size());
}

// ============================================================================
// Seeing
// ============================================================================
// Steps along the line a quarter of a cell at a time. A flyer sees over
// furniture; nobody sees across the room/corridor seal.
bool Mobs::lineClear(const Maze &maze, const Mob &mob, Vector2 to) const {
  const float dist = length(to);
  const int steps = (int)(dist / (maze.getCellSize() / 4.0f)) + 1;
  for (int i = 1; i < steps; ++i) {
    const float t = (float)i / steps;
    const int x = maze.toGridX(mob.body.pos.x + to.x * t);
    const int y = maze.toGridY(mob.body.pos.y + to.y * t);
    if (mob.body.flies ? maze.getCell(x, y) == Maze::CELL_WALL : maze.isSolid(x, y))
      return false;
    if (maze.isSealedFrom(x, y, mob.body.area))
      return false;
  }
  return true;
}

Mobs::Sight Mobs::look(const Maze &maze, const Mob &mob, const Player &player) const {
  const Vector2 to = between(maze, mob.body.pos, player.getPosition());
  Sight s;
  s.dist = length(to);
  if (s.dist > 0.01f)
    s.dir = scaled(to, 1.0f / s.dist);
  s.sameSide = mob.body.area == player.getAreaState() &&
               (mob.body.area == AreaState::CORRIDOR ||
                roomAt(maze, mob.body.pos) == m_playerRoom);
  s.clear = s.sameSide && s.dist < kNoticeRange && lineClear(maze, mob, to);
  return s;
}

// ============================================================================
// update
// ============================================================================
void Mobs::update(float dt, const Underworld &below, uint32_t seed, Player &player) {
  if (m_filledAtShift != below.shiftCount())
    populate(below, seed);
  const Maze &maze = below.maze();
  const Vector2 pos = player.getPosition();
  const int px = maze.wrapX(maze.toGridX(pos.x)), py = maze.wrapY(maze.toGridY(pos.y));
  if (px != m_fieldX || py != m_fieldY) {
    m_field.build(maze, px, py, kFieldReach);
    m_fieldX = px;
    m_fieldY = py;
  }
  m_ear = pos;
  m_playerRoom = player.getAreaState() == AreaState::ROOM ? roomAt(maze, pos) : -1;

  if (player.swing().hitting())
    takeSwing(maze, player);
  for (Mob &mob : m_mobs)
    think(dt, maze, mob, player);
  spread(maze);
  updateBolts(dt, maze, player);

  std::erase_if(m_mobs, [](const Mob &m) {
    return m.state == MobState::DYING && m.timer <= 0.0f;
  });
  m_mobs.insert(m_mobs.end(), m_arriving.begin(), m_arriving.end());
  m_arriving.clear();
}

void Mobs::tell(const Maze &maze, const Player &player, Mood &mood) const {
  for (const Mob &mob : m_mobs) {
    if (!mob.awake() || length(between(maze, player.getPosition(), mob.body.pos)) > 700.0f)
      continue;
    ++(isDark(mob.type) ? mood.darks : mood.bones);
    mood.darkBoss |= mob.type == MobType::HOODED_ONE;
  }
}

void Mobs::say(const Maze &maze, const Mob &mob, const char *what) {
  const MobDef &def = mobDef(mob.type);
  m_sounds.push_back({std::string(def.voice) + "_" + what,
                      between(maze, m_ear, mob.body.pos), def.pitch});
}

// Everything in reach is hit as the bat comes round to it, once a swing.
void Mobs::takeSwing(const Maze &maze, Player &player) {
  const Swing &swing = player.swing();
  const float bat = Swing::angle(swing.time);
  for (Mob &mob : m_mobs) {
    if (mob.state == MobState::DYING || mob.struckBy == swing.id)
      continue;
    const Vector2 to = between(maze, player.getPosition(), mob.body.pos);
    const float dist = length(to);
    if (dist > Swing::kReach + mob.body.radius)
      continue;
    // One he is standing in is hit whichever way he aims.
    const Vector2 dir = dist > 0.01f ? scaled(to, 1.0f / dist) : swing.aim;
    if (dist > mob.body.radius + 8.0f) {
      // Degrees from the aim, the way this swing is going.
      const float at = swing.side() * RAD2DEG *
                       std::atan2(swing.aim.x * dir.y - swing.aim.y * dir.x,
                                  swing.aim.x * dir.x + swing.aim.y * dir.y);
      if (std::abs(at) > Swing::kArc / 2.0f || at > bat)
        continue;
    }
    if (!look(maze, mob, player).clear)
      continue;

    const MobDef &def = mobDef(mob.type);
    mob.struckBy = swing.id;
    mob.health -= Swing::kDamage;
    mob.flash = 0.10f;
    // Away from him, bent towards where he swung.
    Vector2 push = {dir.x + swing.aim.x, dir.y + swing.aim.y};
    push = scaled(push, 1.0f / std::max(0.01f, length(push)));
    const bool dead = mob.health <= 0.0f;
    mob.shove = scaled(push, (dead ? 520.0f : 440.0f) * (1.0f - def.weight));
    if (dead) {
      mob.state = MobState::DYING;
      mob.timer = isBoss(mob.type) ? 0.9f : 0.45f;
      ++m_kills;
      m_bossKills += isBoss(mob.type);
    } else if (def.weight < 0.5f) {
      mob.state = MobState::HURT; // a heavy one carries on regardless
      mob.timer = 0.28f;
    } else if (mob.state == MobState::IDLE) {
      mob.state = MobState::CHASE;
    }
    say(maze, mob, dead ? "die" : "hurt");
    m_impacts.push_back({!dead                ? Impact::Kind::HIT
                         : isBoss(mob.type) ? Impact::Kind::BOSS_KILL
                                              : Impact::Kind::KILL,
                         mob.body.pos, push});
  }
}

void Mobs::think(float dt, const Maze &maze, Mob &mob, Player &player) {
  const MobDef &def = mobDef(mob.type);
  const Sight sight = look(maze, mob, player);
  mob.timer -= dt;
  mob.clock += dt;
  mob.rest -= dt;
  mob.flash -= dt;
  mob.moving = false;
  if (mob.shove.x != 0.0f || mob.shove.y != 0.0f) {
    mob.body.move(maze, scaled(mob.shove, dt));
    mob.shove = scaled(mob.shove, std::exp(-10.0f * dt));
    if (length(mob.shove) < 4.0f)
      mob.shove = {0, 0};
  }
  auto enter = [&](MobState s, float seconds) {
    mob.state = s;
    mob.timer = seconds;
  };

  switch (mob.state) {
  case MobState::DYING:
    break;

  case MobState::IDLE: {
    const bool room = mob.body.area == AreaState::ROOM;
    if (sight.sameSide && sight.dist < (room ? kNoticeRange : kHearRange) &&
        !player.vitals().dead()) {
      // All of them, but not on the same tick.
      enter(MobState::NOTICE, 0.25f + (float)rng::range(m_rng, 0, 30) / 100.0f);
      say(maze, mob, "notice");
      break;
    }
    if (sight.dist > 1000.0f)
      break; // nobody to see it amble
    if (mob.timer <= 0.0f) {
      const float a = (float)rng::range(m_rng, 0, 359) * DEG2RAD;
      const bool stand = rng::range(m_rng, 0, 2) > 0;
      mob.aim = stand ? Vector2{0, 0} : Vector2{std::cos(a), std::sin(a)};
      mob.timer = (float)rng::range(m_rng, 60, 200) / 100.0f;
    }
    if (mob.aim.x != 0.0f || mob.aim.y != 0.0f) {
      mob.body.move(maze, scaled(mob.aim, def.speed * kAmble * dt));
      mob.moving = true;
      mob.facesLeft = mob.aim.x < 0.0f;
    }
    break;
  }

  case MobState::NOTICE:
    mob.facesLeft = sight.dir.x < 0.0f;
    if (mob.timer <= 0.0f)
      enter(MobState::CHASE, 0.0f);
    break;

  case MobState::CHASE:
    if (player.vitals().dead() || (!sight.sameSide && !isDark(mob.type))) {
      enter(MobState::IDLE, 0.5f); // he left the room; it does not follow
      mob.aim = {0, 0};
      break;
    }
    // Now and then, each at its own moment: its clock began at random.
    if ((int)(mob.clock / 2.7f) != (int)((mob.clock - dt) / 2.7f))
      say(maze, mob, "prowl");
    chase(dt, maze, mob, sight);
    if (mob.state != MobState::CHASE || !sight.clear || mob.rest > 0.0f)
      break;
    {
      const float bite = 10.0f + mob.body.radius + 8.0f; // his radius, its own, a bit
      bool now = false;
      switch (def.attack) {
      case Attack::BITE: now = sight.dist < bite; break;
      case Attack::LEAP: now = sight.dist < 125.0f; break;
      case Attack::DIVE: now = sight.dist < kOrbit * 1.4f; break;
      case Attack::SLAM: now = sight.dist < kSlamReach * 0.8f; break;
      case Attack::SUMMON: now = true; break;
      }
      if (now) {
        if (def.attack == Attack::SUMMON)
          mob.casting = mob.turns++ % 3 != 0 ||
                        summonedAlive() + kSummonAtOnce > kMaxSummoned;
        enter(MobState::WINDUP, windupOf(mob));
        say(maze, mob, def.attack == Attack::SUMMON && !mob.casting ? "summon" : "attack");
        mob.aim = sight.dir;
        mob.landed = false;
      }
    }
    break;

  case MobState::WINDUP:
    mob.facesLeft = sight.dir.x < 0.0f;
    // It keeps its aim on him until just before it goes: then he can sidestep.
    if (mob.timer > 0.15f)
      mob.aim = sight.dir;
    if (mob.timer <= 0.0f) {
      enter(MobState::STRIKE, def.strike);
      if (mob.casting)
        cast(mob);
      else if (def.attack == Attack::SUMMON)
        summon(maze, mob);
      if (def.attack == Attack::SLAM)
        m_impacts.push_back({Impact::Kind::SLAM, mob.body.pos, {0, 0}});
    }
    break;

  case MobState::STRIKE:
    strike(maze, mob, sight, player, dt);
    if (mob.timer <= 0.0f) {
      enter(MobState::RECOVER, def.recover);
      switch (def.attack) {
      case Attack::LEAP: mob.rest = 1.6f; break;
      case Attack::DIVE: mob.rest = 0.9f + (float)rng::range(m_rng, 0, 120) / 100.0f; break;
      case Attack::SUMMON: mob.rest = 0.7f; break;
      default: mob.rest = 0.0f; break;
      }
    }
    break;

  case MobState::RECOVER:
  case MobState::HURT:
    if (mob.timer <= 0.0f)
      enter(MobState::CHASE, 0.0f);
    break;
  }
}

void Mobs::chase(float dt, const Maze &maze, Mob &mob, const Sight &sight) {
  const MobDef &def = mobDef(mob.type);
  mob.moving = true;
  if (!sight.clear) {
    walkField(dt, maze, mob);
    return;
  }
  mob.atDoor = mob.lost = 0.0f;
  mob.facesLeft = sight.dir.x < 0.0f;
  Vector2 go = sight.dir;
  if (def.attack == Attack::DIVE) {
    // Round him at arm's length: along the circle, plus a pull back onto it.
    // Which way round is fixed for each by its type and where its clock began.
    const float side = ((int)mob.type + (int)(mob.clock / 7.0f)) % 2 ? 1.0f : -1.0f;
    const float pull = std::clamp((sight.dist - kOrbit) / 40.0f, -1.0f, 1.0f);
    go = {sight.dir.x * pull - sight.dir.y * side, sight.dir.y * pull + sight.dir.x * side};
    go = scaled(go, 1.0f / std::max(0.01f, length(go)));
  } else if (def.attack == Attack::SUMMON) {
    if (sight.dist < kKeepAway) {
      go = scaled(go, -1.0f);
    } else if (sight.dist < kKeepAway * 1.4f) {
      mob.moving = false;
      return;
    }
  } else if (sight.dist < 10.0f + mob.body.radius) {
    mob.moving = false; // close enough
    return;
  }
  mob.body.move(maze, scaled(go, def.speed * dt));
}

// One cell downhill at a time, through the middle of each cell so that nothing
// catches on a corner. When the next cell is over the threshold, a dark one
// waits a moment and is then across, the way the player crosses.
void Mobs::walkField(float dt, const Maze &maze, Mob &mob) {
  const float cell = (float)maze.getCellSize();
  const int x = maze.toGridX(mob.body.pos.x), y = maze.toGridY(mob.body.pos.y);
  const int here = m_field.at(maze, x, y);
  int best = here, bx = x, by = y;
  if (here != FlowField::kFar) {
    constexpr int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
    for (int i = 0; i < 4; ++i) {
      const int d = m_field.at(maze, x + dx[i], y + dy[i]);
      if (d == FlowField::kFar || d >= best)
        continue;
      const int room = m_room[maze.getIndex(x + dx[i], y + dy[i])];
      const bool door = maze.isSealedFrom(x + dx[i], y + dy[i], mob.body.area);
      if (door && (!isDark(mob.type) || (room >= 0 && m_safe[room])))
        continue; // bones stay in, and nothing enters a landing room
      best = d;
      bx = x + dx[i];
      by = y + dy[i];
    }
  }
  if (best == here) {
    // No way on. After a while it gives up and waits where it is.
    mob.moving = false;
    if ((mob.lost += dt) > kForget) {
      mob.state = MobState::IDLE;
      mob.lost = 0.0f;
      mob.aim = {0, 0};
    }
    return;
  }
  mob.lost = 0.0f;

  const bool door = maze.isSealedFrom(bx, by, mob.body.area);
  const Vector2 target = door ? Vector2{(x + 0.5f) * cell, (y + 0.5f) * cell}
                              : Vector2{(bx + 0.5f) * cell, (by + 0.5f) * cell};
  const Vector2 to = {target.x - mob.body.pos.x, target.y - mob.body.pos.y};
  const float dist = length(to), step = mobDef(mob.type).speed * dt;
  if (door && dist < 12.0f) {
    mob.moving = false;
    if ((mob.atDoor += dt) >= kDoorDelay) {
      mob.atDoor = 0.0f;
      mob.body.pos = {(bx + 0.5f) * cell, (by + 0.5f) * cell};
      mob.body.area = mob.body.area == AreaState::ROOM ? AreaState::CORRIDOR
                                                       : AreaState::ROOM;
    }
    return;
  }
  if (dist > 0.01f) {
    mob.facesLeft = std::abs(to.x) > 4.0f ? to.x < 0.0f : mob.facesLeft;
    mob.body.move(maze, scaled(to, std::min(step, dist) / dist));
  }
}

void Mobs::strike(const Maze &maze, Mob &mob, const Sight &sight, Player &player,
                  float dt) {
  const MobDef &def = mobDef(mob.type);
  const float touch = 10.0f + mob.body.radius;
  switch (def.attack) {
  case Attack::BITE:
    if (!mob.landed && sight.clear && sight.dist < touch + 14.0f)
      hitPlayer(mob, sight, player, def.damage, 170.0f);
    break;
  case Attack::LEAP:
  case Attack::DIVE:
    mob.body.move(maze, scaled(mob.aim, (def.attack == Attack::LEAP ? kLeapSpeed : kDiveSpeed) * dt));
    mob.facesLeft = mob.aim.x < 0.0f;
    if (!mob.landed && sight.clear && sight.dist < touch + 4.0f)
      hitPlayer(mob, sight, player, def.damage, 220.0f);
    break;
  case Attack::SLAM:
    if (!mob.landed && sight.sameSide && sight.dist < kSlamReach)
      hitPlayer(mob, sight, player, def.damage, 520.0f);
    break;
  case Attack::SUMMON:
    if (!mob.landed && sight.clear && sight.dist < touch + 24.0f)
      hitPlayer(mob, sight, player, def.damage, 420.0f);
    break;
  }
}

void Mobs::hitPlayer(Mob &mob, const Sight &sight, Player &player, float damage,
                     float shove) {
  mob.landed = true;
  if (player.takeHit(damage, scaled(sight.dir, shove), mobDef(mob.type).name))
    m_impacts.push_back({Impact::Kind::PLAYER_HURT, player.getPosition(), sight.dir});
}

int Mobs::summonedAlive() const {
  return (int)std::count_if(m_mobs.begin(), m_mobs.end(), [](const Mob &m) {
    return m.summoned && m.state != MobState::DYING;
  });
}

// Three in a fan, the middle one straight at him.
void Mobs::cast(const Mob &by) {
  constexpr float kSpread = 20.0f * DEG2RAD;
  for (int i = -1; i <= 1; ++i) {
    const float c = std::cos(i * kSpread), s = std::sin(i * kSpread);
    const Vector2 dir = {by.aim.x * c - by.aim.y * s, by.aim.x * s + by.aim.y * c};
    m_bolts.push_back({by.body.pos, scaled(dir, Bolt::kSpeed), by.body.area});
  }
}

void Mobs::updateBolts(float dt, const Maze &maze, Player &player) {
  for (Bolt &bolt : m_bolts) {
    bolt.life -= dt;
    bolt.pos = {bolt.pos.x + bolt.vel.x * dt, bolt.pos.y + bolt.vel.y * dt};
    const int x = maze.toGridX(bolt.pos.x), y = maze.toGridY(bolt.pos.y);
    const Vector2 to = between(maze, bolt.pos, player.getPosition());
    bool spent = maze.getCell(x, y) == Maze::CELL_WALL || maze.isSealedFrom(x, y, bolt.area);
    if (!spent && bolt.area == player.getAreaState() &&
        length(to) < 10.0f + Bolt::kRadius) {
      spent = true;
      const Vector2 dir = scaled(bolt.vel, 1.0f / Bolt::kSpeed);
      if (player.takeHit(Bolt::kDamage, scaled(dir, 200.0f), mobDef(MobType::HOODED_ONE).name))
        m_impacts.push_back({Impact::Kind::PLAYER_HURT, player.getPosition(), dir});
    }
    if (spent) {
      bolt.life = 0.0f;
      m_impacts.push_back({Impact::Kind::BOLT, bolt.pos, {0, 0}});
    }
  }
  std::erase_if(m_bolts, [](const Bolt &b) { return b.life <= 0.0f; });
}

void Mobs::summon(const Maze &maze, const Mob &by) {
  int alive = summonedAlive();
  const float cell = (float)maze.getCellSize();
  const int x = maze.toGridX(by.body.pos.x), y = maze.toGridY(by.body.pos.y);
  int made = 0;
  for (int i = 0; i < 12 && made < kSummonAtOnce && alive < kMaxSummoned; ++i) {
    const int cx = x + rng::range(m_rng, -2, 2), cy = y + rng::range(m_rng, -2, 2);
    if (maze.isSolid(cx, cy) || maze.isSealedFrom(cx, cy, by.body.area))
      continue;
    // add() may move the vector think() is walking, so they join after it.
    const MobDef &def = mobDef(MobType::SHRIEKER);
    Mob mob{};
    mob.type = MobType::SHRIEKER;
    mob.body.pos = {(cx + 0.5f) * cell, (cy + 0.5f) * cell};
    mob.body.radius = def.radius;
    mob.body.area = by.body.area;
    mob.body.flies = true;
    mob.health = def.health;
    mob.clock = (float)rng::range(m_rng, 0, 600) / 100.0f;
    mob.state = MobState::NOTICE;
    mob.timer = 0.4f;
    mob.summoned = true;
    m_arriving.push_back(mob);
    ++made;
    ++alive;
  }
}

// Pushes overlapping mobs apart, half each.
void Mobs::spread(const Maze &maze) {
  std::vector<Mob *> awake;
  for (Mob &m : m_mobs)
    if (m.awake())
      awake.push_back(&m);
  for (size_t i = 0; i < awake.size(); ++i)
    for (size_t j = i + 1; j < awake.size(); ++j) {
      Mob &a = *awake[i], &b = *awake[j];
      if (a.body.area != b.body.area || a.body.flies != b.body.flies)
        continue;
      const Vector2 d = between(maze, a.body.pos, b.body.pos);
      const float room = a.body.radius + b.body.radius, dist = length(d);
      if (dist >= room)
        continue;
      const Vector2 n = dist > 0.01f ? scaled(d, 1.0f / dist) : Vector2{1, 0};
      const float push = (room - dist) * 0.25f;
      a.body.move(maze, scaled(n, -push));
      b.body.move(maze, scaled(n, push));
    }
}
