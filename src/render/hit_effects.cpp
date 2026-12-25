#include "render/hit_effects.hpp"
#include "render/theme.hpp"
#include <algorithm>
#include <cmath>

static constexpr float kStar = 0.09f;

float HitEffects::roll() {
  unsigned h = ++m_rolls * 2654435761u;
  h ^= h >> 15;
  h *= 2246822519u;
  h ^= h >> 13;
  return (float)(h & 0xffffu) / 65535.0f;
}

void HitEffects::burst(Vector2 pos, Vector2 dir, int count, float speed, Color a,
                       Color b) {
  const float ahead = std::atan2(dir.y, dir.x);
  const float width = dir.x == 0.0f && dir.y == 0.0f ? 2.0f * PI : 1.8f;
  for (int i = 0; i < count; ++i) {
    const float angle = ahead + (roll() - 0.5f) * width;
    const float v = speed * (0.35f + 0.65f * roll());
    m_chips[m_next] = {pos, {std::cos(angle) * v, std::sin(angle) * v},
                       0.2f + 0.25f * roll(), roll() < 0.6f ? a : b};
    m_next = (m_next + 1) % m_chips.size();
  }
}

void HitEffects::freeze(int ticks) {
  if (m_time - m_lastFreeze < 0.3f && m_time > m_lastFreeze)
    ticks = std::min(ticks, 2);
  m_freeze = std::max(m_freeze, ticks);
  m_lastFreeze = m_time;
}

void HitEffects::take(const Impact &hit) {
  auto shake = [&](float t) { m_trauma = std::min(1.0f, std::max(m_trauma, t)); };
  auto land = [&](float kick) {
    m_kick = {hit.dir.x * kick, hit.dir.y * kick};
    m_starAt = hit.pos;
    m_star = kStar;
  };
  switch (hit.kind) {
  case Impact::Kind::HIT:
    burst(hit.pos, hit.dir, 10, 280.0f, theme::ink, theme::highlight);
    shake(0.30f);
    land(8.0f);
    freeze(5);
    break;
  case Impact::Kind::KILL:
    burst(hit.pos, hit.dir, 16, 330.0f, theme::ink, theme::inkDim);
    shake(0.5f);
    land(12.0f);
    freeze(8);
    break;
  case Impact::Kind::BOSS_KILL:
    burst(hit.pos, {0, 0}, 60, 420.0f, theme::highlight, theme::bad);
    shake(1.0f);
    freeze(18);
    break;
  case Impact::Kind::PLAYER_HURT:
    // Kept well under his own blows: in a crowd this comes twice a second.
    burst(hit.pos, hit.dir, 4, 160.0f, theme::health, theme::bad);
    shake(0.25f);
    m_hurt = 1.0f;
    break;
  case Impact::Kind::SLAM:
    burst(hit.pos, {0, 0}, 40, 380.0f, theme::inkDim, theme::border);
    shake(0.85f);
    break;
  case Impact::Kind::BOLT:
    burst(hit.pos, {0, 0}, 8, 150.0f, theme::radiationGlow, theme::good);
    break;
  }
}

void HitEffects::update(float dt) {
  m_time += dt;
  m_trauma = std::max(0.0f, m_trauma - 2.2f * dt);
  m_hurt = std::max(0.0f, m_hurt - 3.0f * dt);
  m_star = std::max(0.0f, m_star - dt);
  m_kick = {m_kick.x * std::exp(-14.0f * dt), m_kick.y * std::exp(-14.0f * dt)};
  const float drag = std::exp(-7.0f * dt);
  for (Chip &c : m_chips) {
    if (c.life <= 0.0f)
      continue;
    c.life -= dt;
    c.pos = {c.pos.x + c.vel.x * dt, c.pos.y + c.vel.y * dt};
    c.vel = {c.vel.x * drag, c.vel.y * drag};
  }
}

Vector2 HitEffects::cameraOffset() const {
  const float size = 9.0f * m_trauma * m_trauma;
  return {std::round(size * std::sin(m_time * 71.0f) + m_kick.x),
          std::round(size * std::sin(m_time * 89.0f + 1.0f) + m_kick.y)};
}

void HitEffects::draw() const {
  if (m_star > 0.0f) {
    const float arm = 14.0f + 22.0f * (1.0f - m_star / kStar);
    for (float turn : {20.0f, 110.0f})
      DrawRectanglePro({m_starAt.x, m_starAt.y, arm * 2.0f, 4.0f}, {arm, 2.0f}, turn,
                       theme::ink);
  }
  for (const Chip &c : m_chips) {
    if (c.life <= 0.0f)
      continue;
    const int size = c.life > 0.15f ? 4 : 2; // whole art pixels
    DrawRectangle((int)c.pos.x, (int)c.pos.y, size, size, c.colour);
  }
}

void HitEffects::drawHurt(float health) const {
  // Low health leaves a little of it there for good.
  const float low = health < 0.3f ? 0.14f * (1.0f - health / 0.3f) : 0.0f;
  const float a = std::max(m_hurt * 0.18f, low);
  if (a <= 0.0f)
    return;
  const int w = GetScreenWidth(), h = GetScreenHeight(), edge = h / 7;
  const Color on = Fade(theme::health, a), off = Fade(theme::health, 0.0f);
  DrawRectangleGradientV(0, 0, w, edge, on, off);
  DrawRectangleGradientV(0, h - edge, w, edge, off, on);
  DrawRectangleGradientH(0, 0, edge, h, on, off);
  DrawRectangleGradientH(w - edge, 0, edge, h, off, on);
}
