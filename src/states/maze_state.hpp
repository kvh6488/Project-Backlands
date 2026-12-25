#pragma once

#include "core/dev_panel.hpp"
#include "core/render_settings.hpp"
#include "core/viewport.hpp"
#include "ui/ui_manager.hpp"
#include "entities/player.hpp"
#include "render/player_renderer.hpp"
#include "render/entrance_renderer.hpp"
#include "render/hit_effects.hpp"
#include "render/item_renderer.hpp"
#include "render/mob_renderer.hpp"
#include "raylib.h"
#include "states/game_state.hpp"
#include "states/state_common.hpp"
#include "states/run.hpp"
#include "world/maze.hpp"
#include "world/underworld.hpp"
#include "render/maze_renderer.hpp"

// Exploring the maze: input, camera, drawing and popups. Borrows the maze and
// the player from the Run and owns only presentation, so leaving this state
// destroys nothing the run needs.
class MazeState : public GameState {
public:
  // capture is the headless harness's hook set (null in the shipping game);
  // blitScale pins the canvas size so a scripted run's screenshots stay
  // diffable.
  // arrival: see game_state.hpp. For a TILE the area (room or corridor)
  // follows the cell it names.
  MazeState(Run &run, UIManager &uiManager, DevPanel &devPanel,
            CaptureSink *capture = nullptr,
            float blitScale = RenderSettings{}.blitScale,
            Arrival arrival = {});
  ~MazeState() override;

  void onEnter() override;
  void onExit() override;
  void update(float dt, const InputState &in) override;
  void render(const InputState &in) override;
  void snapshot(Telemetry &out) const override;

  // Puts the Run's player where the arrival says, and starts the trip in if it
  // was through an entrance. The part of onEnter a test can run without a
  // window.
  void placePlayer();
  // Shifts the maze under the player and refreshes the cached maps - the
  // entry point the debug panel's button goes through.
  void shiftZones();
  const Maze &getMaze() const { return m_maze; }

private:
  void handleInput(const InputState &in);
  // The hardware's input with the action key resolved, and none once he is dead.
  InputState readInput(InputState in) const;
  // One tick of him and the mobs. Skipped while a blow holds everything still.
  // `placing`: this tick's click was for putting something down.
  void updateFight(float dt, const InputState &in, bool placing);
  void hearImpact(const Impact &hit);
  void updateRadiation(float dt, int x, int y);
  void answerPlayerEvents();
  // The debug panel's buttons.
  void answerDevPanel();
  // Offers the ladder, duct or lift beside the player, and takes it on O.
  void useWayUp(const InputState &in);
  // One tick of the walk through an entrance, and the state switch at its end.
  void updateTravel(float dt);
  // Where the entrances he has found come out, for a map being drawn.
  std::vector<MapMark> knownEntrances() const;

  // Mouse arrives in window pixels; the scene camera thinks in canvas pixels.
  Vector2 windowToCanvas(Vector2 p) const {
    float s = m_renderSettings.blitScale;
    return {p.x / s, p.y / s};
  }

  // Every cached picture of the layout: the debug minimap and the magic
  // book's map. Call after anything that changes the maze.
  void markMapsDirty();
  void closeCupboard();

  // Reference to the global UI Manager
  UIManager &m_uiManager;
  // Development panel. It only edits m_renderSettings and raises request
  // flags; it never touches the world directly.
  DevPanel &m_devPanel;

  // Presentation values the debug panel tunes but the game owns.
  RenderSettings m_renderSettings;
  // Headless capture hooks; see core/capture.hpp. Null when nobody watches.
  CaptureSink *m_capture;

  // --- Core Systems ---
  Run &m_run;
  Underworld &m_underworld; // m_run.underworld()
  Maze &m_maze;             // m_underworld.maze()
  Player &m_player; // m_run.player
  Arrival m_arrival;
  Travel m_travel;
  // Scene camera, in CANVAS space: zoom pinned at 1.0, offset = canvas centre.
  Camera2D m_camera{};
  // Canvas = window / blitScale, recomputed each tick (the window resizes).
  Viewport m_canvas;
  MazeRenderer m_renderer;
  ItemRenderer m_itemRenderer;
  PlayerRenderer m_playerRenderer;
  EntranceRenderer m_entranceRenderer;
  MobRenderer m_mobRenderer;
  HitEffects m_effects;
  DrawQueue m_drawQueue; // the Y-sorted pass: player + furniture

  // --- Visual Effects ---
  Shader m_tripShader;
  int m_tripTimeLoc;
  int m_tripStrengthLoc;
  float m_totalTime;
  RenderTexture2D m_screenTarget;

  // Interaction State
  int m_focusedCupboardX = -1;
  int m_focusedCupboardY = -1;

  // Radiation rendering state
  float m_radiationFlickerTimer = 0.0f;
  float m_radiationDarknessAlpha = 0.0f;
  float m_radiationNextFlickerTime = 4.0f;

  // Attempts a magic book spawn at the player's current tile and records the
  // outcome in the UI. Shared by the mushroom-trip path and the debug button.
  void attemptMagicBookSpawn();

  // Apparent world-space shift the trip shader gives the scene at the magic
  // book's position this frame. See the implementation for the derivation.
  Vector2 computeTripFollowOffset() const;

  // --- State flags for Popups ---
  bool m_inRadiationZone = false;
  bool m_isDroppingItem = false;

  // --- Fighting ---
  float m_keptClick = 0.0f; // see fight() in state_common.hpp
  InputState m_late;        // presses that came while everything stood still
  float m_dying = -1.0f;    // seconds since he died, or below 0
};
