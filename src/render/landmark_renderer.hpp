#pragma once

#include "render/draw_queue.hpp"
#include "world/overworld.hpp"
#include <raylib.h>

// ============================================================================
// LandmarkRenderer — ruins, stones and shacks (world/landmarks.hpp)
// ============================================================================
// Each piece goes into the DrawQueue on its own, by the row it stands on, so
// the player walks in between the stones of a circle. A piece that covers him
// is drawn faded, as a tree is.
//
// The frames are those of tools/build_landmarks_sheet.py, which draws the
// sheet.
// ============================================================================
class LandmarkRenderer : public Drawer {
public:
  LandmarkRenderer() = default;
  ~LandmarkRenderer();
  LandmarkRenderer(const LandmarkRenderer &) = delete;
  LandmarkRenderer &operator=(const LandmarkRenderer &) = delete;

  void loadTextures();
  // Binds `world` until the queue is flushed.
  void collect(const Overworld &world, const Camera2D &camera, DrawQueue &queue);
  // Drawer: piece b of landmark a.
  void drawQueued(int landmark, int piece) const override;
  // The player's world position.
  void setFocus(Vector2 worldPos) { m_focus = worldPos; }

private:
  Texture2D m_sheet{};
  const Overworld *m_world = nullptr;
  Camera2D m_camera{};
  Vector2 m_focus{};
};
