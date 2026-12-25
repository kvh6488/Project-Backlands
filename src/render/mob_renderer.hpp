#pragma once

#include "entities/mobs.hpp"
#include "render/draw_queue.hpp"
#include <raylib.h>
#include <vector>

// ============================================================================
// MobRenderer — the mobs, the marks they leave, and only their eyes
// ============================================================================
// Three passes, because a mob belongs to three layers:
//   drawFlat   on the floor, under everything: a flyer's shadow, and the dust
//              a slam raises, which gathers over just what it will hit
//   collect    the mobs themselves, in the Y-sorted queue
//   drawEyes   after the corridor's light mask, so that outside the light a
//              dark mob is a pair of eyes and nothing else
// assets/mobs.png is built by tools/build_mobs_sheet.py, which says what is in
// which column; kFrames in the .cpp must match the counts it prints.
// ============================================================================
class MobRenderer : public Drawer {
public:
  ~MobRenderer();
  void loadTextures();

  // Binds the mobs that would be seen, until the next call. `near` is the
  // player: a mob is drawn at the copy of itself nearest him.
  void bind(const Mobs &mobs, const Maze &maze, const Player &player);
  void drawFlat() const;
  void collect(DrawQueue &queue) const;
  void drawEyes() const;
  // Lit by themselves, so they too are drawn after the mask.
  void drawBolts() const;
  void drawQueued(int index, int) const override;

private:
  struct Seen {
    const Mob *mob;
    Vector2 pos;
  };
  void drawDust(const Mob &mob, Vector2 pos) const;
  static int frameOf(const Mob &mob);
  static Rectangle destOf(const Seen &s);

  const Maze *m_maze = nullptr;
  Texture2D m_sheet{};
  std::vector<Seen> m_seen;
  std::vector<Vector2> m_bolts;
};
