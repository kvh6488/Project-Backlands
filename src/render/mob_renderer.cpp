#include "render/mob_renderer.hpp"
#include "core/asset_load.hpp"
#include "core/grid.hpp"
#include "render/theme.hpp"
#include "render/view_bounds.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr int kFrame = 32; // art px
constexpr int kIdle = 0, kWalk = 4, kAttack = 8, kHurt = 15, kDeath = 17;
constexpr int kEyeRows = (int)MobType::COUNT; // the dark family again, eyes only
struct Counts {
  int attack, death;
};
constexpr Counts kFrames[(size_t)MobType::COUNT] = {
    {4, 6}, {5, 6}, {4, 6}, {4, 5}, {4, 6}, {4, 6}, // bone
    {5, 6}, {4, 6}, {4, 6}, {4, 5}, {7, 6},         // dark
};
// How far through a state that lasts `whole` seconds, 0 to 1.
float through(float left, float whole) {
  return whole > 0.0f ? std::clamp(1.0f - left / whole, 0.0f, 0.999f) : 0.0f;
}
} // namespace

MobRenderer::~MobRenderer() {
  if (IsWindowReady())
    UnloadTexture(m_sheet);
}

void MobRenderer::loadTextures() {
  m_sheet = assets::loadTexture("assets/mobs.png", "MobRenderer");
}

void MobRenderer::bind(const Mobs &mobs, const Maze &maze, const Player &player) {
  m_seen.clear();
  m_maze = &maze;
  const Vector2 near = player.getPosition();
  for (const Mob &mob : mobs.all()) {
    // From inside a room only what is in it; from a corridor only corridors.
    if (mob.body.area != player.getAreaState())
      continue;
    const Vector2 d = Mobs::between(maze, near, mob.body.pos);
    if (std::abs(d.x) > 1400.0f || std::abs(d.y) > 900.0f)
      continue;
    if (!isCellRenderable(maze, maze.toGridX(mob.body.pos.x),
                          maze.toGridY(mob.body.pos.y), player.getAreaState()))
      continue;
    m_seen.push_back({&mob, {near.x + d.x, near.y + d.y}});
  }
  m_bolts.clear();
  auto glow = [&](Vector2 pos, AreaState area) {
    const Vector2 d = Mobs::between(maze, near, pos);
    if (area == player.getAreaState())
      m_bolts.push_back({near.x + d.x, near.y + d.y});
  };
  for (const Bolt &bolt : mobs.bolts())
    glow(bolt.pos, bolt.area);
  // One it is about to throw gathers in front of it, on every other tick.
  for (const Seen &s : m_seen)
    if (s.mob->casting && s.mob->state == MobState::WINDUP &&
        (int)(s.mob->clock * 30.0f) % 2)
      glow({s.pos.x + s.mob->aim.x * 22.0f, s.pos.y + s.mob->aim.y * 22.0f - 10.0f},
           s.mob->body.area);
}

int MobRenderer::frameOf(const Mob &mob) {
  const MobDef &def = mobDef(mob.type);
  const Counts &n = kFrames[(size_t)mob.type];
  const int cycle = (int)(mob.clock / 0.13f) % 4;
  if (mob.state == MobState::DYING)
    return kDeath + (int)(through(mob.timer, isBoss(mob.type) ? 0.9f : 0.45f) * n.death);
  if (mob.flash > 0.0f)
    return kHurt + 1;
  switch (mob.state) {
  case MobState::HURT: return kHurt;
  // The first half of the attack frames wind it up, the rest land it.
  case MobState::WINDUP:
    return kAttack + (int)(through(mob.timer, windupOf(mob)) * (n.attack / 2));
  case MobState::STRIKE:
    return kAttack + n.attack / 2 +
           (int)(through(mob.timer, def.strike) * (n.attack - n.attack / 2));
  default: return (mob.moving ? kWalk : kIdle) + cycle;
  }
}

// Standing on the bottom of its body; the sheet keeps every walker's feet on
// the frame's last row. A flyer hangs above its shadow.
Rectangle MobRenderer::destOf(const Seen &s) {
  const float size = kFrame * grid::WORLD_SCALE;
  float x = s.pos.x, y = s.pos.y + s.mob->body.radius + 4.0f;
  if (s.mob->body.flies)
    y += 6.0f + std::round(3.0f * std::sin(s.mob->clock * 5.0f));
  // It shivers as it winds up, so the eye goes to the one about to strike.
  if (s.mob->state == MobState::WINDUP)
    x += (int)(s.mob->clock * 30.0f) % 2 ? 2.0f : 0.0f;
  return {std::round(x - size / 2.0f), std::round(y - size), size, size};
}

void MobRenderer::drawFlat() const {
  for (const Seen &s : m_seen) {
    const Mob &mob = *s.mob;
    if (mob.body.flies && mob.state != MobState::DYING)
      DrawEllipse((int)s.pos.x, (int)(s.pos.y + 14.0f), 11.0f, 5.0f, Fade(theme::ground, 0.4f));
    if (mobDef(mob.type).attack == Attack::SLAM)
      drawDust(mob, s.pos);
  }
}

// ============================================================================
// drawDust
// ============================================================================
// The giant's warning and its blow. Puffs lie evenly over the ground the slam
// covers (a sunflower spiral: the i-th of n at radius sqrt(i/n), each turned by
// the golden angle, which never lines up into rows). They thicken as it winds
// up, are flung out when it lands, then thin away. The outermost reach exactly
// kSlamReach, so standing clear of the dust is standing clear of the blow.
// ============================================================================
void MobRenderer::drawDust(const Mob &mob, Vector2 pos) const {
  float alpha, size, spread = 1.0f;
  const MobDef &def = mobDef(mob.type);
  switch (mob.state) {
  case MobState::WINDUP: {
    const float t = through(mob.timer, def.windup);
    alpha = 0.10f + 0.25f * t;
    size = 9.0f + 9.0f * t;
    break;
  }
  case MobState::STRIKE:
    alpha = 0.60f;
    size = 22.0f;
    spread = 0.5f + 0.5f * through(mob.timer, def.strike);
    break;
  case MobState::RECOVER: {
    const float t = through(mob.timer, def.recover);
    alpha = 0.50f * (1.0f - t) * (1.0f - t);
    size = 22.0f + 6.0f * t;
    break;
  }
  default:
    return;
  }
  constexpr int kPuffs = 30;
  const Color colour = Fade(theme::dust, alpha);
  for (int i = 0; i < kPuffs; ++i) {
    const float turn = (float)i * 2.39996f;
    const float far = std::sqrt((i + 0.5f) / kPuffs) * (Mobs::kSlamReach - size) * spread;
    const float drift = 2.0f * std::sin(mob.clock * 3.0f + (float)i);
    const float x = pos.x + std::cos(turn) * far + drift, y = pos.y + std::sin(turn) * far;
    // It lies on the floor: smaller against a wall, and none inside one.
    auto wall = [&](float wx, float wy) {
      return m_maze->getCell(m_maze->toGridX(wx), m_maze->toGridY(wy)) == Maze::CELL_WALL;
    };
    float r = size * (0.7f + 0.3f * std::sin((float)i * 1.7f));
    while (r > 0.0f && (wall(x - r, y) || wall(x + r, y) || wall(x, y - r) || wall(x, y + r)))
      r -= 4.0f;
    if (r <= 0.0f)
      continue;
    // A disc in rows of one art pixel, or it would be smoother than the floor.
    const int px = (int)grid::WORLD_SCALE;
    for (int row = -(int)r / px; row <= (int)r / px; ++row) {
      const float half = std::sqrt(std::max(0.0f, r * r - (float)(row * px * row * px)));
      const int w = (int)half / px * px;
      if (w > 0)
        DrawRectangle((int)x / px * px - w, ((int)y / px + row) * px, 2 * w, px, colour);
    }
  }
}

void MobRenderer::drawBolts() const {
  for (Vector2 at : m_bolts) {
    const int x = (int)at.x / 2 * 2, y = (int)at.y / 2 * 2;
    DrawRectangle(x - 12, y - 8, 24, 16, Fade(theme::good, 0.30f));
    DrawRectangle(x - 8, y - 12, 16, 24, Fade(theme::good, 0.30f));
    DrawRectangle(x - 8, y - 6, 16, 12, theme::ground);
    DrawRectangle(x - 6, y - 8, 12, 16, theme::ground);
    DrawRectangle(x - 6, y - 4, 12, 8, theme::good);
    DrawRectangle(x - 4, y - 6, 8, 12, theme::good);
    DrawRectangle(x - 2, y - 2, 4, 4, theme::ink);
  }
}

void MobRenderer::collect(DrawQueue &queue) const {
  for (size_t i = 0; i < m_seen.size(); ++i)
    queue.push((int)(m_seen[i].pos.y + m_seen[i].mob->body.radius + 4.0f), *this, (int)i);
}

void MobRenderer::drawQueued(int index, int) const {
  const Seen &s = m_seen[index];
  Rectangle src = {(float)frameOf(*s.mob) * kFrame, (float)s.mob->type * kFrame,
                   kFrame, kFrame};
  if (s.mob->facesLeft)
    src.width = -src.width;
  DrawTexturePro(m_sheet, src, destOf(s), {0, 0}, 0.0f, WHITE);
}

void MobRenderer::drawEyes() const {
  for (const Seen &s : m_seen) {
    const int frame = frameOf(*s.mob);
    if (!isDark(s.mob->type) || frame >= kHurt)
      continue;
    const int row = kEyeRows + (int)s.mob->type - (int)MobType::STALKER;
    Rectangle src = {(float)frame * kFrame, (float)row * kFrame, kFrame, kFrame};
    if (s.mob->facesLeft)
      src.width = -src.width;
    DrawTexturePro(m_sheet, src, destOf(s), {0, 0}, 0.0f, WHITE);
  }
}
