#pragma once

#include "audio/music_player.hpp"
#include "audio/sound_player.hpp"
#include "core/capture.hpp"
#include "core/input_state.hpp"
#include "core/render_settings.hpp"
#include "core/window_state.hpp"
#include "core/dev_panel.hpp"
#include "ui/ui_manager.hpp"
#include "states/game_state.hpp"
#include "states/run.hpp"
#include <memory>
#include <optional>
#include <utility>
#include <vector>

// Which world the run starts in. A run begins on the surface; scenarios and
// --world maze can start below.
enum class StartWorld { MAZE, OVERWORLD };

// Everything main() decides before the window exists. Defaults are the
// shipping game; the headless harness (dev/headless_mode.hpp) fills in the
// rest. The three pointers are non-owning: main keeps the objects alive for
// longer than the Application.
struct AppConfig {
  unsigned int seed = 0;
  // Human-readable origin of the seed, purely for the startup log.
  const char *seedNote = nullptr;
  StartWorld startWorld = StartWorld::OVERWORLD;
  // Where the player starts in it. A scenario's `spawn` line makes this a
  // tile; the shipping game always uses the world's spawn.
  Arrival arrival;
  // Items already in the bag. Set by a scenario's `give` lines.
  std::vector<std::pair<ItemType, int>> give;
  // Start the clock on this run day and hour instead of Day 0. Set by --day
  // or a scenario's `day` line; -1 = the shipping start.
  int startDay = -1;
  float startHour = (float)Calendar::kStartHour;

  // Hidden window, no frame pacing, no ImGui. Ticks run flat out.
  bool headless = false;
  int windowW = 1280;
  int windowH = 720;
  float blitScale = RenderSettings{}.blitScale;

  InputSource *input = nullptr;   // null = the keyboard
  CaptureSink *capture = nullptr; // null = nobody is watching
  DevPanel *devPanel = nullptr;   // null = no debug panel, and no ImGui
};

// How run() should behave.
struct RunConfig {
  int maxTicks = -1; // -1 = until the window closes or the input runs out
};


// The Application class encapsulates the window and state machine.
class Application {
public:
  explicit Application(const AppConfig &config);
  ~Application();

  // The frame loop. Every tick advances the simulation by exactly kFixedDt
  // of game time regardless of wall-clock frame time: SetTargetFPS paces the
  // loop to real time when a window is up, and a headless run simply omits
  // the pacing to fast-forward. One code path for play and test.
  // Returns the number of ticks that ran.
  int run(const RunConfig &config = RunConfig{});

  static constexpr float kFixedDt = 1.0f / 60.0f;

private:
  // The state a run begins in, as the config asks.
  std::unique_ptr<GameState> firstState(Arrival arrival);
  // Plays the tick's cues, empties the list, and moves the music along.
  void hear();
  // Throws the finished run away and starts the next, on a seed of its own.
  void beginNewRun();

  const AppConfig m_config;
  const bool m_headless;
  WindowState m_window; // its size, remembered between runs

  // Where each tick's InputState comes from. Hardware in the shipping game;
  // m_input points at m_hardwareInput unless the config supplied a source.
  HardwareInput m_hardwareInput;
  InputSource *m_input;
  CaptureSink *m_capture;
  // Declared before every state so it outlives them: states borrow it. Always
  // holds a run; optional only so that one can be replaced by the next.
  std::optional<Run> m_run;
  UIManager m_uiManager;
  SoundPlayer m_sound; // never opened when headless
  MusicMix m_mix;
  MusicPlayer m_music; // closes before m_sound, which owns the device
  std::map<std::string, int> m_heard; // for the telemetry
  // m_devPanel points at the do-nothing m_noPanel unless the config supplied
  // one. Held here rather than by a state so that the panel, and F1, carry on
  // across state switches.
  DevPanel m_noPanel;
  DevPanel *m_devPanel;
  std::unique_ptr<GameState> m_currentState;
};
