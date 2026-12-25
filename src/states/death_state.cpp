#include "states/death_state.hpp"
#include "core/window_state.hpp"
#include "render/theme.hpp"
#include <algorithm>

DeathState::DeathState(const Run &run, CaptureSink *capture)
    : m_run(run), m_capture(capture) {}

void DeathState::update(float dt, const InputState &in) {
  m_time += dt;
  if (in.toggleFullscreen)
    toggleFullscreen();
  // Not at once: he was hammering these keys a second ago.
  if (m_time > 0.8f && (in.action || in.interact || in.mouseLeftPressed))
    requestNewRun();
}

void DeathState::render(const InputState &) {
  BeginDrawing();
  ClearBackground(theme::ground);
  const float scale = std::min(GetScreenWidth() / 1280.0f, GetScreenHeight() / 720.0f);
  const float shown = std::min(1.0f, m_time / 0.8f);
  auto line = [&](const char *text, float y, float size, Color colour) {
    const int s = (int)(size * scale);
    DrawText(text, (GetScreenWidth() - MeasureText(text, s)) / 2,
             (int)(GetScreenHeight() / 2.0f + y * scale), s, Fade(colour, shown));
  };
  const int day = m_run.calendar.day();
  line("YOU DIED", -190, 80, theme::bad);
  line(TextFormat("Killed by %s", m_run.player.lastHarm()), -85, 30, theme::ink);
  line(TextFormat("Survived %d day%s", day, day == 1 ? "" : "s"), -10, 30, theme::highlight);
  line(TextFormat("Kills: %d", m_run.mobs.kills()), 35, 30, theme::highlight);
  if (m_run.mobs.bossKills() > 0)
    line(TextFormat("Bosses: %d", m_run.mobs.bossKills()), 80, 30, theme::highlight);
  if (m_time > 0.8f)
    line("Press E to begin again", 170, 24, theme::inkDim);
  if (m_capture)
    m_capture->onFrameReady();
  EndDrawing();
}

void DeathState::snapshot(Telemetry &out) const {
  out.areaState = "DEAD";
  m_run.snapshotClock(out);
  out.health = 0.0f;
  out.kills = m_run.mobs.kills();
}
