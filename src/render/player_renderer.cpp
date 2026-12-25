#include "render/player_renderer.hpp"
#include "core/asset_load.hpp"
#include "core/grid.hpp"
#include "render/theme.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

PlayerRenderer::PlayerRenderer()
    : m_playerTexture({}), m_currentFrame(0), m_frameTimer(0.0f) {}

void PlayerRenderer::loadTextures() {
  if (IsWindowReady()) {
    m_playerTexture = assets::loadTexture(
        "assets/inspector_spritesheet.png", "PlayerRenderer");
    m_weapons = assets::loadTexture("assets/weapons.png", "PlayerRenderer");
  } else {
    std::cerr << "[ERROR] Window not ready. Cannot load textures!" << std::endl;
  }
}

PlayerRenderer::~PlayerRenderer() {
  if (IsWindowReady()) {
    UnloadTexture(m_playerTexture);
    UnloadTexture(m_weapons);
  }
}

// ============================================================================
// Update — Animation Timer
// ============================================================================
// Advances the walk cycle frame based on a fixed-rate timer.
// This is the standard approach in 2D top-down pixel games: the animation
// plays at a constant cadence (~6.7 FPS) regardless of player velocity.
//
// When the player stops moving, we snap back to frame 0 (idle pose) and
// reset the timer. The facing direction is preserved so the idle sprite
// faces the direction the player was last walking.
// ============================================================================
void PlayerRenderer::animate(float dt, bool walking) {
  if (walking) {
    // Accumulate time and advance frames when the budget is exceeded.
    // Using subtraction (not reset to 0) preserves fractional overflow,
    // keeping the animation smooth even if dt varies between frames.
    m_frameTimer += dt;
    while (m_frameTimer >= FRAME_DURATION) {
      m_currentFrame = (m_currentFrame + 1) % FRAME_COUNT;
      m_frameTimer -= FRAME_DURATION;
      m_footfall = true;
    }
  } else {
    // Player stopped — snap to idle pose (frame 0), reset timer.
    m_currentFrame = 0;
    m_frameTimer = 0.0f;
  }
}

// ============================================================================
// Render — Draw Player Sprite
// ============================================================================
// Pure read-only: reads the current animation frame and facing direction
// from state, computes the source rectangle into the spritesheet, and draws.
//
// The FacingDirection enum values (0–3) map directly to spritesheet rows,
// so the enum value is the tile row.
// ============================================================================
Rectangle PlayerRenderer::destFor(const Player &player, int frame) {
  // Source tile: column = animation frame (0-3), row = facing direction (0-3).
  int row = static_cast<int>(player.getFacingDirection());
  return grid::destFor(grid::srcTile(frame, row), player.getPosition().x,
                       player.getPosition().y);
}

void PlayerRenderer::collect(const Player &player, DrawQueue &queue) {
  m_subject = &player;
  // The sprite is drawn centred on the position, so its feet are half a
  // sprite below it.
  Rectangle dest = destFor(player, m_currentFrame);
  queue.push((int)std::floor(player.getPosition().y + dest.height / 2.0f),
             *this);
}

void PlayerRenderer::drawQueued(int, int) const {
  const Player &player = *m_subject;
  int row = static_cast<int>(player.getFacingDirection());
  Rectangle source = grid::srcTile(m_currentFrame, row);
  Rectangle dest = destFor(player, m_currentFrame);

  // The pose. Whatever is outside the clip rows is cut off in whole art
  // pixels; the rest stays where it was. Clipping goes with neither scale nor
  // spin: no trip uses both.
  const float s = grid::WORLD_SCALE;
  const float dy = std::round(m_pose.dy);
  const float top = dy - dest.height / 2.0f, bottom = dy + dest.height / 2.0f;
  const float cutTop = std::max(0.0f, std::round((m_pose.clipTop - top) / s));
  const float cutBottom = std::max(0.0f, std::round((bottom - m_pose.clipBottom) / s));
  source.y += cutTop;
  source.height -= cutTop + cutBottom;
  if (source.height <= 0.0f)
    return;
  dest.y += dy + cutTop * s;
  // His weight goes with the bat: back as it is drawn back, then well into it.
  if (player.swing().showing() && player.wielded() != ItemType::NONE) {
    const float t = player.swing().time;
    const float lean = t < Swing::kWindup ? -1.0f
                       : t < Swing::kWindup + Swing::kSweep + 0.10f ? 2.0f
                                                                    : 1.0f;
    dest.x += std::round(player.swing().aim.x * lean) * s;
    dest.y += std::round(player.swing().aim.y * lean) * s;
  }
  dest.width *= m_pose.scale;
  dest.height = source.height * s * m_pose.scale;
  // Turn about the middle of the uncut sprite.
  Vector2 origin = {dest.width / 2.0f, grid::CELL * m_pose.scale / 2.0f};

  // Red for a moment after a blow, then blinking while nothing can touch him.
  Color tint = WHITE;
  if (player.sinceHit() < 0.12f)
    tint = theme::bad;
  else if (player.sinceHit() < Player::kUntouchable &&
           (int)(player.sinceHit() * 20.0f) % 2)
    tint = Fade(WHITE, 0.5f);

  // Not while he is climbing, falling or down.
  const bool armed = player.wielded() != ItemType::NONE && m_pose.spin == 0.0f &&
                     m_pose.dy == 0.0f && !player.vitals().dead();
  // Swung round the far side of him, it passes behind.
  const Swing &swing = player.swing();
  const bool behind =
      swing.showing() && std::sin(holdAt(player, swing.time).angle * DEG2RAD) < -0.35f;
  if (armed && behind)
    drawWeapon(player, {dest.x, dest.y});
  DrawTexturePro(m_playerTexture, source, dest, origin, m_pose.spin, tint);
  if (armed && !behind)
    drawWeapon(player, {dest.x, dest.y});
  if (player.healing() >= 0.0f) {
    // How far through it he is, over his head.
    const int x = (int)dest.x - 14, y = (int)dest.y - 30;
    DrawRectangle(x - 2, y - 2, 32, 8, theme::ground);
    DrawRectangle(x, y, (int)(28.0f * std::min(1.0f, player.healing())) / 2 * 2, 4, theme::good);
  }
}

// ============================================================================
// holdAt - where his hand is
// ============================================================================
// At rest there is one pose for each way he faces: from the front and the back
// the bat rests up by his shoulder, on his right hand's side; from either side
// he carries it upright before him. In a swing the hand goes round him at arm's
// length wherever Swing::angle says, which is also what decides who is hit when.
// ============================================================================
PlayerRenderer::Hold PlayerRenderer::holdAt(const Player &player, float swingTime) const {
  const Swing &swing = player.swing();
  if (swing.showing()) {
    const float aim = std::atan2(swing.aim.y, swing.aim.x) * RAD2DEG;
    const float angle = aim + swing.side() * Swing::angle(std::max(0.0f, swingTime));
    return {std::round(std::cos(angle * DEG2RAD) * 7.0f),
            // Flatter than a circle: his arm reaches neither his feet nor his hat.
            std::round(std::sin(angle * DEG2RAD) * 4.0f) + 1.0f, angle};
  }
  constexpr Hold kRest[] = {
      {-5, 4, -100}, // DOWN
      {5, 4, -80},   // UP
      {-4, 3, -110}, // LEFT
      {4, 3, -70},   // RIGHT
  };
  Hold hold = kRest[(int)player.getFacingDirection()];
  hold.y += m_currentFrame % 2; // it dips with every step
  return hold;
}

// ============================================================================
// drawWeapon
// ============================================================================
// assets/weapons.png has the bat drawn at every 15 degrees, so it is never
// turned here, only the nearest frame chosen: its pixels stay on his grid.
// Two fainter bats trail it while a swing is at its fastest.
// ============================================================================
void PlayerRenderer::drawWeapon(const Player &player, Vector2 middle) const {
  const Swing &swing = player.swing();
  auto drawBat = [&](float swingTime, float alpha) {
    constexpr int kAngles = 24;
    const Hold hold = holdAt(player, swingTime);
    const int turn = (int)std::lround(hold.angle * kAngles / 360.0f);
    const int frame = (turn % kAngles + kAngles) % kAngles;
    const Rectangle src = grid::srcTile(frame * 2, 1, 2, 2);
    const float size = src.width * grid::WORLD_SCALE;
    DrawTexturePro(m_weapons, src,
                   {middle.x + hold.x * grid::WORLD_SCALE - size / 2.0f,
                    middle.y + hold.y * grid::WORLD_SCALE - size / 2.0f, size, size},
                   {0, 0}, 0.0f, Fade(WHITE, alpha));
  };
  if (!swing.showing()) {
    drawBat(0.0f, 1.0f);
    return;
  }

  // The air it has just come through: wide and bright at the bat, thinning
  // behind it, and gone soon after it stops.
  const float since = swing.time - Swing::kWindup;
  if (since > 0.0f) {
    const Vector2 at = {player.getPosition().x, player.getPosition().y + 4.0f};
    const float fade = std::clamp(1.0f - (since - Swing::kSweep) / 0.12f, 0.0f, 1.0f);
    const float edge = Swing::kReach;
    for (float back : {0.075f, 0.05f, 0.025f}) {
      const float a = holdAt(player, swing.time).angle,
                  b = holdAt(player, std::max(Swing::kWindup, swing.time - back)).angle;
      DrawRing(at, edge * (0.45f + 4.0f * back), edge, std::min(a, b), std::max(a, b), 20,
               Fade(theme::ink, 0.28f * fade));
    }
  }
  if (swing.sweeping()) {
    drawBat(swing.time - 0.034f, 0.25f);
    drawBat(swing.time - 0.017f, 0.5f);
  }
  drawBat(swing.time, 1.0f);
}
