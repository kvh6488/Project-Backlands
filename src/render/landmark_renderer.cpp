#include "render/landmark_renderer.hpp"
#include "core/asset_load.hpp"
#include "core/grid.hpp"

namespace {

// FRAMES in tools/build_landmarks_sheet.py, in PieceKind's order.
constexpr Rectangle kFrames[(int)PieceKind::COUNT] = {
    {0, 0, 16, 48},   {16, 0, 16, 48},  {32, 0, 16, 48},
    {80, 48, 48, 64}, {128, 48, 32, 48}, {160, 48, 32, 48},
    {80, 0, 64, 48},  {144, 0, 32, 48}, {176, 0, 16, 48}, {192, 0, 16, 48},
    {208, 0, 32, 48}, {0, 48, 80, 96},
};
constexpr float kCoverAlpha = 0.55f;

} // namespace

LandmarkRenderer::~LandmarkRenderer() {
  if (IsWindowReady() && m_sheet.id != 0)
    UnloadTexture(m_sheet);
}

void LandmarkRenderer::loadTextures() {
  m_sheet = assets::loadTexture("assets/landmarks.png", "LandmarkRenderer");
}

// A dozen landmarks at most, so there is no cull: raylib clips what is off
// screen.
void LandmarkRenderer::collect(const Overworld &world, const Camera2D &camera,
                               DrawQueue &queue) {
  m_world = &world;
  m_camera = camera;
  const auto &list = world.landmarks();
  for (int i = 0; i < (int)list.size(); ++i) {
    int x = list[i].x, y = list[i].y;
    world.nearestImage(camera.target, x, y);
    const auto &pieces = list[i].pieces();
    for (int p = 0; p < (int)pieces.size(); ++p)
      queue.push((y + pieces[p].dy + 1) * grid::CELL, *this, i, p);
  }
}

void LandmarkRenderer::drawQueued(int landmark, int piece) const {
  const Landmark &l = m_world->landmarks()[landmark];
  const Piece &p = l.pieces()[piece];
  int x = l.x, y = l.y;
  m_world->nearestImage(m_camera.target, x, y);
  const Rectangle src = kFrames[(int)p.kind];
  const Rectangle dest = grid::destFor(
      src, (float)(x + p.dx) * grid::CELL,
      (float)(y + p.dy + 1) * grid::CELL - src.height * grid::WORLD_SCALE);
  const bool covers = (y + p.dy + 1) * grid::CELL > m_focus.y &&
                      CheckCollisionPointRec(m_focus, dest);
  DrawTexturePro(m_sheet, src, dest, {0, 0}, 0.0f,
                 covers ? Fade(WHITE, kCoverAlpha) : WHITE);
}
