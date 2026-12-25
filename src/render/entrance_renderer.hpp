#pragma once

#include "core/viewport.hpp"
#include "render/draw_queue.hpp"
#include "world/overworld.hpp"
#include "world/underworld.hpp"
#include <raylib.h>

// ============================================================================
// EntranceRenderer — both ends of every maze entrance
// ============================================================================
// One renderer for both worlds, because the two ends share a sheet and a lift
// works the same from either side.
//
// What lies in the ground (hatch, sinkhole) is drawn flat with the terrain,
// so whoever climbs in is always on top of it. What stands up (vent stack,
// lift, ladder, duct) goes through the Y-sorted DrawQueue. A lift is queued
// twice, its cabin at the back edge of its tiles and its doors at the front
// edge, so a passenger sorts in between and the doors close over them.
//
// Wrap-aware like the rest: each entrance is drawn at its image nearest the
// camera, since the camera works in unwrapped world pixels.
// ============================================================================
class EntranceRenderer : public Drawer {
public:
  EntranceRenderer() = default;
  ~EntranceRenderer();
  EntranceRenderer(const EntranceRenderer &) = delete;
  EntranceRenderer &operator=(const EntranceRenderer &) = delete;

  void loadTextures();

  // How far open lift `index` is, 0 to 1. Every other lift is shut.
  void setLiftDoors(int index, float open) {
    m_movingLift = index;
    m_doorsOpen = open;
  }

  // The surface: the flat ones now, inside BeginMode2D...
  void drawFlat(const Overworld &world, const Camera2D &camera, bool unlocked) const;
  // ...and the standing ones into the queue. Binds `world` until the flush.
  void collect(const Overworld &world, const Camera2D &camera, DrawQueue &queue);
  // The maze: every fixture the player can see from where they are.
  void collect(const Underworld &below, const Camera2D &camera,
               AreaState state, DrawQueue &queue);

  // Drawer: part of entrance `index`.
  void drawQueued(int index, int part) const override;

private:
  enum Part { WHOLE, LIFT_CABIN, LIFT_DOORS };
  void drawLiftDoors(Rectangle portal, int index) const;
  // `src` centred on a footprint `w` tiles wide, standing on row `bottomY`.
  static Rectangle standing(Rectangle src, int x, int bottomY, int w);

  Texture2D m_sheet{};
  int m_movingLift = -1;
  float m_doorsOpen = 0.0f;
  // Bound by collect(); exactly one is set.
  const Overworld *m_above = nullptr;
  const Underworld *m_below = nullptr;
  Camera2D m_camera{};
};
