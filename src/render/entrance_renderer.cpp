#include "render/entrance_renderer.hpp"
#include "core/asset_load.hpp"
#include "core/grid.hpp"
#include "render/entrance_sprites.hpp"
#include "render/view_bounds.hpp"
#include <cmath>
#include <rlgl.h>

EntranceRenderer::~EntranceRenderer() {
  if (IsWindowReady() && m_sheet.id != 0)
    UnloadTexture(m_sheet);
}

void EntranceRenderer::loadTextures() {
  m_sheet = assets::loadTexture("assets/entrances.png", "EntranceRenderer");
}

Rectangle EntranceRenderer::standing(Rectangle src, int x, int bottomY, int w) {
  return grid::standingOn(src, x + w - 1, bottomY, w);
}

void EntranceRenderer::drawFlood(const Overworld &world, Rectangle src,
                                 Rectangle dest) const {
  // Plain blending would thin the canvas's own alpha and darken the pool while
  // it fades, so alpha gets its own factors: it only ever adds up.
  rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE,
                            RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
  BeginBlendMode(BLEND_CUSTOM_SEPARATE);
  DrawTexturePro(m_sheet, src, dest, {0, 0}, 0.0f, Fade(WHITE, world.floodLevel()));
  EndBlendMode();
}

void EntranceRenderer::drawFlat(const Overworld &world, const Camera2D &camera,
                                bool unlocked) const {
  for (const Entrance &e : world.entrances()) {
    if (e.underwater())
      continue;
    int x = e.x, y = e.y;
    world.nearestImage(camera.target, x, y);
    Rectangle src{};
    if (e.type == EntranceType::HATCH)
      src = e.shut == Shut::SNOW ? entsprite::kHatchSnowed
            : e.opened           ? entsprite::kHatchOpen
                                 : entsprite::kHatchShut;
    else if (e.type == EntranceType::SINKHOLE)
      src = unlocked ? entsprite::kSinkholeOpen : entsprite::kSinkholeShut;
    if (src.width > 0)
      DrawTexturePro(m_sheet, src,
                     grid::destFor(src, (float)x * grid::CELL, (float)y * grid::CELL),
                     {0, 0}, 0.0f, WHITE);
    if (e.floodsInStorm() && e.shut != Shut::SNOW && world.floodLevel() > 0.0f) {
      src = e.type == EntranceType::HATCH ? entsprite::kHatchFlooded : entsprite::kVentPool;
      // A pool spreads one tile past the footprint.
      drawFlood(world, src,
                grid::destFor(src, (float)(x - 1) * grid::CELL, (float)(y - 1) * grid::CELL));
    }
  }
}

// A handful of entrances, so there is no cull: raylib clips what is off screen.
void EntranceRenderer::collect(const Overworld &world, const Camera2D &camera,
                               DrawQueue &queue) {
  m_above = &world;
  m_below = nullptr;
  m_camera = camera;
  const auto &list = world.entrances();
  for (int i = 0; i < (int)list.size(); ++i) {
    const Entrance &e = list[i];
    int x = e.x, y = e.y;
    world.nearestImage(camera.target, x, y);
    if (e.underwater()) {
      continue;
    } else if (e.type == EntranceType::VENT) {
      // Whoever is climbing in stands in its mouth, so in front of it.
      queue.push((i == m_inUse ? y : y + 1) * grid::CELL, *this, i, WHOLE);
    } else if (e.type == EntranceType::LIFT) {
      queue.push(y * grid::CELL, *this, i, LIFT_CABIN);
      queue.push((y + 1) * grid::CELL, *this, i, LIFT_DOORS);
    }
  }
}

void EntranceRenderer::collect(const Underworld &below, const Camera2D &camera,
                               AreaState state, DrawQueue &queue) {
  m_below = &below;
  m_above = nullptr;
  m_camera = camera;
  const Maze &maze = below.maze();
  const auto &list = below.landings();
  for (int i = 0; i < (int)list.size(); ++i) {
    if (list[i].exitX < 0)
      continue;
    int x = list[i].exitX, y = list[i].exitY;
    // By the cell in front of it: a ladder's own cell is wall.
    if (!isCellRenderable(maze, list[i].x, list[i].y, state))
      continue;
    const bool lift = maze.getItem(x, y) == ItemType::LIFT_DOOR;
    maze.nearestImage(camera.target, x, y);
    if (lift) {
      queue.push(y * grid::CELL, *this, i, LIFT_CABIN);
      queue.push((y + 1) * grid::CELL, *this, i, LIFT_DOORS);
    } else {
      // Its back is to the wall: it sorts at the wall's foot, so whoever is
      // on the ladder is in front of it.
      queue.push(y * grid::CELL, *this, i, WHOLE);
    }
  }
}

void EntranceRenderer::drawLiftDoors(Rectangle frame, Rectangle hole,
                                     int index) const {
  const float open = index == m_inUse ? m_doorsOpen : 0.0f;
  // Each leaf slides into its jamb, on whole art pixels: what is past the
  // edge of the doorway is cut from the leaf's far side.
  const float gone = std::round(open * hole.width / 2.0f);
  const float shown = hole.width / 2.0f - gone;
  if (shown <= 0.0f)
    return;
  const float s = grid::WORLD_SCALE;
  Rectangle l = entsprite::kLiftDoorL, r = entsprite::kLiftDoorR;
  l.x += gone;
  l.width = r.width = shown;
  DrawTexturePro(m_sheet, l,
                 grid::destFor(l, frame.x + hole.x * s, frame.y + hole.y * s),
                 {0, 0}, 0.0f, WHITE);
  DrawTexturePro(m_sheet, r,
                 grid::destFor(r, frame.x + (hole.x + hole.width - shown) * s,
                               frame.y + hole.y * s),
                 {0, 0}, 0.0f, WHITE);
}

void EntranceRenderer::drawQueued(int index, int part) const {
  Rectangle src, dest;
  if (m_above) {
    const Entrance &e = m_above->entrances()[index];
    const Footprint f = footprintOf(e.type);
    int x = e.x, y = e.y;
    m_above->nearestImage(m_camera.target, x, y);
    src = part != WHOLE ? entsprite::kLiftMound
          : e.shut == Shut::SNOW  ? entsprite::kVentSnowed
          : e.opened              ? entsprite::kVentOpen
                                  : entsprite::kVentShut;
    dest = standing(src, x, y + f.h - 1, f.w);
  } else {
    const Maze &maze = m_below->maze();
    const Landing &l = m_below->landings()[index];
    int x = l.exitX, y = l.exitY;
    const ItemType item = maze.getItem(x, y);
    const bool duct = item == ItemType::VENT_DUCT;
    maze.nearestImage(m_camera.target, x, y);
    src = part != WHOLE ? entsprite::kLiftPortal
          : duct        ? entsprite::kDuct
                        : entsprite::kLadder;
    dest = part != WHOLE ? standing(src, x - 1, y, 3) : standing(src, x, y, 1);
    if (item == ItemType::LADDER)
      dest.y += entsprite::kLadderFeet * grid::WORLD_SCALE;
  }
  if (part == LIFT_DOORS)
    drawLiftDoors(dest,
                  m_above ? entsprite::kMoundDoorway : entsprite::kPortalDoorway,
                  index);
  else
    DrawTexturePro(m_sheet, src, dest, {0, 0}, 0.0f, WHITE);
  if (m_above && part == WHOLE && m_above->floodLevel() > 0.0f) {
    const Entrance &e = m_above->entrances()[index];
    if (e.floodsInStorm() && e.shut != Shut::SNOW)
      drawFlood(*m_above, entsprite::kVentFlooded, dest);
  }
}
