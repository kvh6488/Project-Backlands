#include "core/application.hpp"
#include "core/asset_load.hpp"
#include "core/grid.hpp"
#include "core/debug_log.hpp"
#include "items/item_database.hpp"
#include "items/crafting_system.hpp"
#include "states/maze_state.hpp"
#include "states/overworld_state.hpp"


Application::Application(const AppConfig &config)
    : m_config(config), m_headless(config.headless),
      m_input(config.input ? config.input : &m_hardwareInput),
      m_capture(config.capture), m_run(std::in_place, config.seed),
      m_uiManager(config.windowW, config.windowH),
      m_devPanel(config.devPanel ? config.devPanel : &m_noPanel) {
  // 0. main() has already armed the logger (it logs before we exist).
  // Raylib's own chatter is also tagged "[INFO]", which drowns our messages.
  // Warnings and errors still come through, so real failures (a texture that
  // did not load) remain visible.
  SetTraceLogLevel(LOG_WARNING);
  debuglog::log("SEED", "%u  (%s)", m_run->seed,
                config.seedNote ? config.seedNote : "unspecified");
  debuglog::log("SEED", "reproduce with:  Backlands.exe --seed %u", m_run->seed);
  if (config.startDay >= 0) {
    m_run->calendar.setDay(config.startDay, config.startHour);
    debuglog::log("DEV", "clock starts on Day %d, %s", m_run->calendar.day(),
                  seasonId(m_run->calendar.season()));
  }
  if (config.devPanel) {
    debuglog::log("DEV", "debug tools armed  (F1 toggles the panel)");
  }
  if (m_headless) {
    debuglog::log("HEADLESS", "hidden %dx%d window, blit x%.1f, no pacing",
                  config.windowW, config.windowH, config.blitScale);
  }

  // 1. Initialize Raylib System. Headless keeps the GL context (the render
  // texture and the trip shader need one) but hides the window and drops
  // SetTargetFPS so ticks run back-to-back; the fixed dt keeps the simulation
  // seeing 1/60 s per tick regardless.
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | (m_headless ? FLAG_WINDOW_HIDDEN : 0));
  InitWindow(config.windowW, config.windowH, "Project Backlands");
  SetWindowMinSize(config.windowW, config.windowH);
  if (!m_headless) {
    if (m_window.load(WindowState::kFile))
      m_window.apply();
    SetTargetFPS(60);
  }
  // 1.5 Set Window Icon
  // The player's sprite facing left: column 0, row 2 (FacingDirection::LEFT).
  Image iconImage =
      assets::loadImage("assets/inspector_spritesheet.png", "Application");
  if (IsImageReady(iconImage)) {
    ImageCrop(&iconImage, grid::srcTile(0, 2));
    SetWindowIcon(iconImage);
    UnloadImage(iconImage);
  }

  if (!m_headless) {
    m_sound.open();
    m_music.open();
  }

  // 2. The GL context exists now, so the debug panel can start ImGui
  m_devPanel->onWindowReady();

  // 2.5 Initialize Item Database
  ItemDatabase::init();
  CraftingSystem::init();

  // 3. Set Initial State
  for (const auto &[type, count] : config.give) {
    for (int i = 0; i < count; ++i)
      m_run->player.addItem(type);
  }
  m_currentState = firstState(config.arrival);
  m_currentState->onEnter();
}

std::unique_ptr<GameState> Application::firstState(Arrival arrival) {
  if (m_config.startWorld == StartWorld::OVERWORLD)
    return std::make_unique<OverworldState>(*m_run, m_uiManager, *m_devPanel, m_capture,
                                            m_config.blitScale, arrival);
  return std::make_unique<MazeState>(*m_run, m_uiManager, *m_devPanel, m_capture,
                                     m_config.blitScale, arrival);
}

// The next seed follows from the last, so a chain of runs can be replayed. The
// states hold references into the Run, so the old one must be gone first.
void Application::hear() {
  if (m_capture)
    for (const SoundCue &cue : m_run->sounds)
      ++m_heard[cue.name];
  m_sound.play(m_run->sounds);
  m_run->sounds.clear();
  m_mix.update(kFixedDt, m_run->mood);
  m_music.update(kFixedDt, m_mix);
}

void Application::beginNewRun() {
  const unsigned int seed = rng::streamSeed(m_run->seed, rng::Stream::NEXT_RUN) | 1u;
  m_currentState->onExit();
  m_currentState.reset();
  m_uiManager.reset();
  m_run.emplace(seed);
  if (m_config.startDay >= 0)
    m_run->calendar.setDay(m_config.startDay, m_config.startHour);
  debuglog::log("SEED", "new run: %u", seed);
  m_currentState = firstState({});
  m_currentState->onEnter();
}

Application::~Application() {
  if (m_currentState) {
    m_currentState->onExit();
  }
  m_devPanel->onWindowClosing();
  if (!m_headless && m_window.width > 0) {
    m_window.save(WindowState::kFile);
  }
  CloseWindow();
}

int Application::run(const RunConfig &config) {
  int tick = 0;
  for (; !WindowShouldClose(); ++tick) {
    if (config.maxTicks >= 0 && tick >= config.maxTicks) {
      break;
    }
    if (m_input->finished(tick)) {
      break;
    }

    // F1 is deliberately outside InputState: it is a dev-tool switch, not a
    // player action, and a scripted scenario must not be able to reach it.
    if (!m_headless && IsKeyPressed(KEY_F1)) {
      m_devPanel->toggle();
    }

    if (!m_headless) {
      m_window.track();
    }

    InputState in = m_input->sample(tick);
    // A click on the debug panel is the panel's, not the game's. Without this
    // gate a slider drag also placed items and picked up inventory.
    if (m_devPanel->wantsMouse()) {
      in.mouseLeftPressed = in.mouseLeftDown = false;
      in.mouseRightPressed = false;
      in.wheel = 0; // it is scrolling the panel
    }

    if (m_currentState) {
      if (m_capture) {
        m_capture->beginTick(tick);
      }
      m_run->mood = {};
      m_currentState->update(kFixedDt, in);
      m_currentState->render(in);
      hear();
      if (m_capture) {
        Telemetry t;
        m_currentState->snapshot(t);
        t.sounds = m_heard;
        for (int i = 0; i < MusicMix::LAYERS; ++i)
          t.music[MusicMix::kNames[i]] = m_mix.level((MusicMix::Layer)i);
        m_capture->endTick(tick, t);
      }

      // Honour a transition only here, after the frame is fully drawn. The
      // state that raised the request is still live during update/render, so
      // destroying it any earlier would pull the object out from under itself.
      if (m_currentState->hasPendingTransition()) {
        if (m_currentState->wantsQuit()) {
          break; // ~Application calls onExit on the way out
        }
        if (m_currentState->wantsNewRun()) {
          beginNewRun();
          continue;
        }
        std::unique_ptr<GameState> next = m_currentState->takeNextState();
        m_currentState->onExit();
        m_currentState = std::move(next);
        m_currentState->onEnter();
      }
    }
  }
  return tick;
}
