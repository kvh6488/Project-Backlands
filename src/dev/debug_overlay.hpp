#pragma once

#include "core/dev_panel.hpp"
#include "core/render_settings.hpp"
#include "entities/player.hpp"
#include "dev/panel_state.hpp"
#include "raylib.h"
#include "world/maze.hpp"
#include "world/overworld.hpp"
#include <algorithm>
#include <vector>

// ============================================================================
// DebugOverlay — Development tooling, kept out of the shipping UI
// ============================================================================
// A single ImGui window of development instruments. On top, always there: the
// date and weather, the way to the other world, and a refill. Under that,
// folding sections, in one order for both worlds - Time, Entrances, Map, Here,
// then what only one world has - and a section open in one is open in the
// other. What is open is remembered between runs (dev/panel_state.hpp).
//
// Two rules keep it from leaking into the game:
//
//   1. It is a *view*. Settings the game needs regardless live in
//      RenderSettings, which MazeState owns; the overlay edits them by
//      reference. Only debug-only state (the minimap texture, the forcing
//      flags, the status strings) is owned here.
//   2. Its buttons call the same public entry points the real systems will use.
//      "Regenerate Tic-Tac-Toe Zones" raises the same request flag the eventual
//      in-game trigger will, so the button keeps exercising the shipping path.
//
// Everything the game sees of it is DevPanel (core/dev_panel.hpp): this class
// adds the drawing and owns ImGui outright, start-up to shutdown. main()
// attaches one for --dev; F1 then shows and hides it. A build configured with
// BACKLANDS_DEV_TOOLS=OFF contains neither this file nor ImGui.
// ============================================================================

class DebugOverlay : public DevPanel {
public:
  void onWindowReady() override;
  void onWindowClosing() override;
  void toggle() override {
    m_visible = !m_visible;
    remember("panel shown", m_visible);
  }
  bool wantsMouse() const override;

  // Draws the panel. Call last, after all game UI — ImGui must own the final
  // draw of the frame. Regenerates the minimap first when dirty, so it is safe
  // to call inside BeginDrawing but not inside a BeginTextureMode block.
  void render(Player &player, Underworld &below, const Overworld &above,
              const Calendar &cal, RenderSettings &settings, float scale) override;
  // The surface's panel.
  void render(Player &player, Overworld &world, const Calendar &cal,
              RenderSettings &settings, float scale) override;

private:
  // --- Panel sections ---
  // Each starts with section(), which draws the folding header and says
  // whether to go on.
  bool section(const char *name, bool openAtFirst = false);
  void drawHeader(const Calendar &cal, const char *otherWorld);
  void drawTimeSection(const Calendar &cal);
  void skipTo(const Calendar &cal, int64_t seasonTicks) {
    m_requestTicks = std::max<int64_t>(0, seasonTicks - cal.seasonTicks());
  }
  void drawWorldSection(Maze &maze);
  void drawViewSection(RenderSettings &settings);
  void drawLightingSection(RenderSettings &settings);
  void drawTripSection(Player &player);
  void drawMagicBookSection(Maze &maze);
  void drawMinimapSection(Player &player, Maze &maze, RenderSettings &settings);
  void drawHereSection(Player &player, Overworld &world, const Calendar &cal);
  void drawIslandSection(Overworld &world);
  // `below` null: the surface ends. Otherwise the rooms they come out in.
  void drawEntrancesSection(Player &player, const Overworld &world,
                            const Underworld *below);
  void drawMobsSection();
  void drawLandmarksSection(Player &player, const Overworld &world);
  void drawIslandMapSection(Player &player, Overworld &world, const Calendar &cal);
  void requestTeleport(int x, int y) {
    m_teleportX = x;
    m_teleportY = y;
    m_triggerTeleport = true;
  }

  // Opens the panel window around `body`; shared by both render overloads.
  template <typename Body> void panel(float scale, Body body);

  // Redraws the cached god-view minimap, one pixel per cell.
  void generateMap(Maze &maze, const RenderSettings &settings);
  // One pixel per coarse cell, sampled at its centre tile. The samples are
  // cached per island; only the colouring is redone when the date moves.
  void generateIslandMap(const Overworld &world, const Calendar &cal);

  // Scoped ImGui theme, so the panel's look does not bleed into any other
  // ImGui window added later.
  void pushTheme();
  void popTheme();

  // Keeps a value for the next run.
  void remember(const char *name, int value) {
    if (m_state.set(name, value))
      m_state.save(kStateFile);
  }
  static constexpr const char *kStateFile = "debug_panel.ini";
  PanelState m_state;
  int m_foldAll = -1; // this frame: 1 opens every section, 0 shuts them

  bool m_visible = true;

  // Minimap cache
  RenderTexture2D m_mapTexture{};
  bool m_showRadiation = true;

  // Island map cache
  Texture2D m_islandTexture{};
  int m_islandView = 0; // 0 = biomes and snow, 1 = height, 2 = degrees C
  std::vector<TileSample> m_islandSamples;
  uint32_t m_islandSamplesSeed = 0;
  float m_islandMapShift = 0.0f; // and the weather's degrees then
  double m_islandMapYearDay = -1.0; // the date the map was coloured for
};
