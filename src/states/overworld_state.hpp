#pragma once

#include "core/render_settings.hpp"
#include "core/viewport.hpp"
#include "core/dev_panel.hpp"
#include "core/grid.hpp"
#include "render/draw_queue.hpp"
#include "render/entrance_renderer.hpp"
#include "render/landmark_renderer.hpp"
#include "render/weather_renderer.hpp"
#include "render/item_renderer.hpp"
#include "render/overworld_renderer.hpp"
#include "render/player_renderer.hpp"
#include "render/step_effects.hpp"
#include "states/game_state.hpp"
#include "states/run.hpp"
#include "states/state_common.hpp"
#include "ui/ui_manager.hpp"
#include "world/overworld.hpp"
#include <raylib.h>

// ============================================================================
// OverworldState — the surface: walking the island
// ============================================================================
// The hub world: seeded, rendered, walkable, observable, and turning through
// the seasons on the Run's calendar. The maze entrances stand on it: this
// state notices when the player finds one, applies the rules for opening it
// (entrance_rules.hpp) and plays the way down. No weather yet.
//
// Borrows the island and the player from the Run, exactly like MazeState, so
// the two states are interchangeable behind GameState. The bag and the hotbar work
// here; maze furniture (cupboards, doors, the magic book) simply is not.
//
// Frame pipeline (a cut-down MazeState::render - no light mask, no trip
// shader, no radiation):
//   1. Scene into m_screenTarget: terrain, snow prints, hatches and
//      sinkholes, then the Y-sorted queue (player, wetland squishes, dropped
//      items, standing entrances, landmarks, props).
//   2. Blit to the window at blitScale, extreme weather over it, then
//      UIManager, then the DevPanel.
// ============================================================================
class OverworldState : public GameState {
public:
  // arrival: see game_state.hpp. The wrap scenario starts at the seam.
  OverworldState(Run &run, UIManager &uiManager, DevPanel &devPanel,
                 CaptureSink *capture = nullptr,
                 float blitScale = RenderSettings{}.blitScale,
                 Arrival arrival = {});

  void onEnter() override;
  void onExit() override;
  void update(float dt, const InputState &in) override;
  void render(const InputState &in) override;
  void snapshot(Telemetry &out) const override;

  // Puts the Run's player where the arrival says. The half of onEnter a test
  // can run without a window.
  void placePlayer();

  // Builds a new island from `seed` and respawns on it - the shipping entry
  // point the debug panel's "new seed" button goes through.
  void regenerate(unsigned int seed);

  const Overworld &getWorld() const { return m_world; }

  // Chunks further than this from the camera are dropped from the cache.
  static constexpr int kRetainChunks = 3;
  // Chunks this near are built ahead, one per tick. The view reaches under two
  // chunks from the player, and this stays inside kRetainChunks, so a
  // prefetched chunk is never evicted before it is drawn.
  static constexpr int kPrefetchChunks = 2;

private:
  void handleInput(const InputState &in);
  void updateCamera();
  // Finding, trying and falling into entrances, and the Day 10 prompt.
  void updateEntrances(const InputState &in);
  // One tick of the walk through an entrance, and the state switch at its end.
  void updateTravel(float dt);
  // The hardware's input with the action key resolved, and none once he is dead.
  InputState readInput(InputState in) const;
  void answerPlayerEvents();
  void beginTravel(Travel::Half half, int entrance, Vector2 outside);
  // The world pixel at the middle of a tile.
  static Vector2 middleOf(int tx, int ty) {
    return {(tx + 0.5f) * grid::CELL, (ty + 0.5f) * grid::CELL};
  }

  Run &m_run;
  UIManager &m_uiManager;
  DevPanel &m_devPanel;
  CaptureSink *m_capture;
  RenderSettings m_renderSettings;

  Overworld &m_world; // m_run.overworld()
  Player &m_player; // m_run.player
  Arrival m_arrival;
  Travel m_travel;

  Camera2D m_camera{};
  Viewport m_canvas;
  RenderTexture2D m_screenTarget{};
  OverworldRenderer m_renderer;
  ItemRenderer m_itemRenderer;
  PlayerRenderer m_playerRenderer;
  EntranceRenderer m_entranceRenderer;
  LandmarkRenderer m_landmarkRenderer;
  WeatherRenderer m_weatherRenderer;
  StepEffects m_stepEffects;
  DrawQueue m_drawQueue;
  float m_totalTime = 0.0f;
  float m_keptClick = 0.0f; // see fight() in state_common.hpp
  float m_dying = -1.0f;    // seconds since he died, or below 0
};
