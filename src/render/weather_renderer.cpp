#include "render/weather_renderer.hpp"
#include "core/grid.hpp"
#include "render/overworld_renderer.hpp"
#include "render/theme.hpp"
#include "world/noise.hpp"
#include <algorithm>
#include <cmath>

namespace {

constexpr uint32_t kSalt = 0x3ea7e12u;
constexpr float kArt = grid::WORLD_SCALE; // canvas px per art px

float wrap(float v, float size) { return v - size * std::floor(v / size); }
float snap(float v) { return std::floor(v / kArt) * kArt; }

} // namespace

WeatherRenderer::~WeatherRenderer() {
  if (IsWindowReady() && m_texture.id != 0)
    UnloadTexture(m_texture);
}

void WeatherRenderer::buildCover(const Overworld &world, const Calendar &cal,
                                 weather::Type type, const Camera2D &camera,
                                 const Viewport &canvas) {
  const float left = camera.target.x - camera.offset.x, top = camera.target.y - camera.offset.y;
  const int tx0 = (int)std::floor(left / grid::CELL) - 1, ty0 = (int)std::floor(top / grid::CELL) - 1;
  const int w = canvas.width / grid::CELL + 4, h = canvas.height / grid::CELL + 4;
  m_x0 = tx0 * grid::CELL - left;
  m_y0 = ty0 * grid::CELL - top;

  // Sampled kEdge past the view, for the blur.
  const int gw = w + 2 * kEdge, gh = h + 2 * kEdge;
  m_cover.assign((size_t)w * h, 1.0f);
  if (type != weather::Type::STORM) {
    std::vector<uint8_t> in((size_t)gw * gh), counts((size_t)gw * gh, 1);
    for (int y = 0; y < gh; ++y)
      for (int x = 0; x < gw; ++x) {
        const int tx = tx0 - kEdge + x, ty = ty0 - kEdge + y;
        const bool snow = world.snowAt(tx, ty, cal) || world.frozenAt(tx, ty, cal);
        in[y * gw + x] = snow == (type == weather::Type::BLIZZARD);
        // Open water inside the snow takes its neighbours' side.
        counts[y * gw + x] = snow || !isWater(world.biomeAt(tx, ty));
      }
    if (type == weather::Type::HEATWAVE) // and the sea is as hot as its shore
      std::fill(counts.begin(), counts.end(), (uint8_t)1);
    std::vector<float> share;
    OverworldRenderer::shareWithin(in, counts, gw, gh, kEdge, share);
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        m_cover[y * w + x] =
            std::clamp(2.0f * share[(y + kEdge) * gw + x + kEdge] - 1.0f, 0.0f, 1.0f);
  }

  m_pixels.resize(m_cover.size());
  for (size_t i = 0; i < m_cover.size(); ++i)
    m_pixels[i] = {255, 255, 255, (unsigned char)std::lround(255.0f * m_cover[i])};
  if (m_texture.id == 0 || w != m_w || h != m_h) {
    if (m_texture.id != 0)
      UnloadTexture(m_texture);
    Image img = GenImageColor(w, h, BLANK);
    m_texture = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(m_texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(m_texture, TEXTURE_WRAP_CLAMP);
  }
  m_w = w;
  m_h = h;
  UpdateTexture(m_texture, m_pixels.data());
}

// Bilinear between tile centres, as the texture is read.
float WeatherRenderer::coverAt(float x, float y) const {
  const float gx = std::clamp((x - m_x0) / grid::CELL - 0.5f, 0.0f, m_w - 1.001f);
  const float gy = std::clamp((y - m_y0) / grid::CELL - 0.5f, 0.0f, m_h - 1.001f);
  const int ix = (int)gx, iy = (int)gy;
  const float fx = gx - ix, fy = gy - iy;
  const float *a = &m_cover[iy * m_w + ix], *b = a + m_w;
  return (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (b[0] * (1 - fx) + b[1] * fx) * fy;
}

void WeatherRenderer::veil(Color c, float alpha, float y, float h) const {
  const Rectangle src = {0, (y - m_y0) / grid::CELL, (float)m_w, h / grid::CELL};
  DrawTexturePro(m_texture, src, {m_x0, y, (float)m_w * grid::CELL, h}, {0, 0}, 0.0f,
                 Fade(c, alpha));
}

// Particle i of `count`, moving at (vx, vy) canvas px a second, give or take a
// third. `part` draws it from its top-left corner at the given alpha.
template <typename Part>
void WeatherRenderer::fall(int count, float vx, float vy, float time, Part part) const {
  constexpr float kMargin = 32.0f; // enters and leaves out of sight
  const float w = m_canvas.width + 2 * kMargin, h = m_canvas.height + 2 * kMargin;
  // `count` is for the usual 853x480 canvas; a bigger one gets more.
  count = (int)(count * (w * h) / ((853 + 2 * kMargin) * (480 + 2 * kMargin)));
  for (int i = 0; i < count; ++i) {
    const float speed = 0.67f + 0.66f * noise::unit(i, 2, kSalt);
    const float x = noise::unit(i, 0, kSalt) * w + vx * speed * time - m_target.x;
    const float y = noise::unit(i, 1, kSalt) * h + vy * speed * time - m_target.y;
    const float px = snap(wrap(x, w) - kMargin), py = snap(wrap(y, h) - kMargin);
    const float cover = coverAt(px, py);
    if (cover > 0.0f)
      part(i, px, py, cover);
  }
}

void WeatherRenderer::storm(float s, float time) const {
  veil(theme::stormGloom, 0.42f * s);
  fall((int)(420 * s), -190.0f, 760.0f, time, [&](int i, float x, float y, float a) {
    // A drop is a slanted streak, three steps down and to the left.
    const float len = (i % 3 + 2) * kArt;
    for (int k = 0; k < 3; ++k)
      DrawRectangleRec({x - k * kArt, y + k * len, kArt, len}, Fade(theme::rain, 0.5f * a));
  });
  // One soft flash about every 12 seconds.
  constexpr float kSlot = 4.0f;
  const int slot = (int)(time / kSlot);
  const float into = time - slot * kSlot;
  if (noise::unit(slot, 7, kSalt) < 0.33f && into < 0.5f)
    veil(theme::lightning, 0.30f * s * (1.0f - into / 0.5f));
}

void WeatherRenderer::blizzard(float s, float time) const {
  const float gust = 0.5f + 0.5f * std::sin(time * 0.7f);
  veil(theme::blizzardVeil, (0.34f + 0.14f * gust) * s);
  // Over snow, white flakes need a shadow to be seen.
  fall((int)(620 * s), -520.0f, 230.0f, time, [&](int i, float x, float y, float a) {
    const float size = (i % 4 == 0 ? 2 : 1) * kArt, len = i % 3 == 0 ? 3 * size : size;
    DrawRectangleRec({x, y + size, len, kArt}, Fade(theme::flakeShade, 0.6f * a));
    DrawRectangleRec({x, y, len, size}, Fade(theme::flake, 0.95f * a));
  });
}

void WeatherRenderer::heatwave(float s, float time) const {
  veil(theme::heat, 0.20f * s);
  // Bands of glare climbing the screen.
  constexpr float kBand = 96.0f;
  const float up = wrap(time * 14.0f, 2 * kBand);
  for (float y = -up; y < m_canvas.height; y += 2 * kBand)
    for (int k = 0; k < (int)(kBand / kArt); ++k) {
      const float t = (k + 0.5f) * kArt / kBand;
      veil(theme::lightning, 0.10f * s * std::sin(t * PI), snap(y) + k * kArt, kArt);
    }
}

void WeatherRenderer::draw(const Overworld &world, const Calendar &cal,
                           const Camera2D &camera, const Viewport &canvas,
                           float blitScale, float time) {
  const weather::Now now = weather::at(world.island().seed(), cal);
  if (!now.active())
    return;
  m_canvas = canvas;
  m_target = camera.target;
  buildCover(world, cal, now.type, camera, canvas);
  Camera2D window{};
  window.zoom = blitScale;
  BeginMode2D(window);
  switch (now.type) {
  case weather::Type::STORM: storm(now.strength, time); break;
  case weather::Type::BLIZZARD: blizzard(now.strength, time); break;
  case weather::Type::HEATWAVE: heatwave(now.strength, time); break;
  case weather::Type::NONE: break;
  }
  EndMode2D();
}
