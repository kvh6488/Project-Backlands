#pragma once

#include <string>

class Player;
class Maze;
class Overworld;
struct Calendar;
class Underworld;
struct RenderSettings;

// ============================================================================
// DevPanel — the game's side of the debug panel
// ============================================================================
// The states report to a development panel (the seed, "the map is stale") and
// drain requests from it ("regenerate", "teleport here"). They do that through
// this class and never see the panel itself, so states/ and core/ compile
// without dev/ or ImGui existing at all.
//
// NULL OBJECT PATTERN. This class is not abstract: used as it is, it is a
// panel that draws nothing and never raises a request. That is what the
// shipping game holds, so no state ever has to ask "is there a panel?".
// DebugOverlay (dev/debug_overlay.hpp) derives from it and raises the flags.
//
// Same shape as InputSource and CaptureSink: main() decides, Application
// borrows. The panel outlives the window, so anything that needs the GL
// context is made in onWindowReady and freed in onWindowClosing.
// ============================================================================
class DevPanel {
public:
  virtual ~DevPanel() = default;

  virtual void onWindowReady() {}
  virtual void onWindowClosing() {}
  virtual void toggle() {}
  // True while the mouse is the panel's, so the game must not act on a click.
  virtual bool wantsMouse() const { return false; }

  // One per world. The last draw of the frame, inside BeginDrawing.
  virtual void render(Player &, Underworld &, const Overworld &, const Calendar &,
                      RenderSettings &, float /*scale*/) {}
  virtual void render(Player &, Overworld &, const Calendar &,
                      RenderSettings &, float /*scale*/) {}

  // The minimap caches the whole maze as a texture. Anything that changes
  // layout must mark it dirty.
  void markMapDirty() { m_mapDirty = true; }
  // The island map caches one pixel per coarse cell; a new island or a
  // changed prop marks it dirty.
  void markIslandMapDirty() { m_islandMapDirty = true; }

  // --- Request flags (polled and cleared by MazeState) ---
  // The overlay never touches the world; it only raises requests, matching the
  // mailbox convention UIManager uses.
  bool triggerTicTacToeRegen() const { return m_triggerTicTacToeRegen; }
  void clearTicTacToeRegen() { m_triggerTicTacToeRegen = false; }

  bool triggerMagicBookSpawn() const { return m_triggerMagicBookSpawn; }
  void clearMagicBookSpawn() { m_triggerMagicBookSpawn = false; }

  bool triggerForceTrip() const { return m_triggerForceTrip; }
  void clearForceTrip() { m_triggerForceTrip = false; }
  bool triggerEndTrip() const { return m_triggerEndTrip; }
  void clearEndTrip() { m_triggerEndTrip = false; }

  // Both states: go to the other world's spawn, skipping the entrances; and
  // fill the bars and hand over sticks and a screwdriver.
  bool triggerSwitchWorld() const { return m_triggerSwitchWorld; }
  void clearSwitchWorld() { m_triggerSwitchWorld = false; }
  bool triggerKit() const { return m_triggerKit; }
  void clearKit() { m_triggerKit = false; }

  // Both states: the clock (runDevClock in states/state_common.hpp). Scrub it
  // to requestedYearDay() within the current summer-to-spring year
  // (Calendar::setYearDay), or skip it on by so many ticks.
  bool triggerSetYearDay() const { return m_triggerSetYearDay; }
  float requestedYearDay() const { return m_requestYearDay; }
  void clearSetYearDay() { m_triggerSetYearDay = false; }
  long long takeSkippedTicks() {
    const long long t = m_requestTicks;
    m_requestTicks = 0;
    return t;
  }

  // Polled and cleared by OverworldState.
  bool triggerNewIsland() const { return m_triggerNewIsland; }
  void clearNewIsland() { m_triggerNewIsland = false; }
  bool triggerRemoveProp() const { return m_triggerRemoveProp; }
  void clearRemoveProp() { m_triggerRemoveProp = false; }
  // Clock ticks per game tick: 1 is real time. Debug-only, so it lives here
  // rather than in the Calendar.
  int timeScale() const { return kTimeScales[m_timeScale]; }
  static constexpr int kTimeScales[] = {1, 10, 60, 240, 1440};

  // Both states: a click on the minimap asks to move the player to that
  // tile. The state snaps it to the nearest standable tile.
  bool triggerTeleport() const { return m_triggerTeleport; }
  int teleportX() const { return m_teleportX; }
  int teleportY() const { return m_teleportY; }
  void clearTeleport() { m_triggerTeleport = false; }

  // Polled by MazeState: jump to the nearest room with one of these in it.
  enum class MobJump { NONE, BONE, DARK, PALE_GIANT, HOODED_ONE };
  MobJump takeMobJump() {
    const MobJump j = m_mobJump;
    m_mobJump = MobJump::NONE;
    return j;
  }
  // Nothing hurts him. Debug-only.
  bool untouchable() const { return m_untouchable; }

  // --- Magic book inspection ---
  // Pinning suppresses the trip-decay despawn so the book stays put for as
  // long as it takes to look at it.
  bool isMagicBookPinned() const { return m_pinMagicBook; }
  // 1.0 glues the book to the table's distorted position; 0.0 leaves it still
  // while the scene swims around it.
  float getBookTripFollow() const { return m_bookTripFollow; }
  float getBookGlowScale() const { return m_bookGlowScale; }

  // Last spawn outcome, surfaced in the panel. This is what separates
  // "never spawned" from "spawned but not drawn".
  void setMagicBookStatus(const std::string &status) {
    m_magicBookStatus = status;
  }

  // Current world seed, shown for easy copying into --seed.
  void setSeed(unsigned int seed) { m_seed = seed; }

protected:
  bool m_mapDirty = true;
  bool m_islandMapDirty = true;

  // Request flags
  bool m_triggerTicTacToeRegen = false;
  bool m_triggerMagicBookSpawn = false;
  bool m_triggerForceTrip = false;
  bool m_triggerEndTrip = false;
  bool m_triggerSwitchWorld = false;
  bool m_triggerKit = false;
  bool m_triggerNewIsland = false;
  bool m_triggerRemoveProp = false;
  bool m_triggerSetYearDay = false;
  float m_requestYearDay = 0.0f;
  long long m_requestTicks = 0;
  int m_timeScale = 0; // index into kTimeScales

  bool m_triggerTeleport = false;
  MobJump m_mobJump = MobJump::NONE;
  bool m_untouchable = false;
  int m_teleportX = 0, m_teleportY = 0;

  // Magic book inspection state
  bool m_pinMagicBook = false;
  float m_bookTripFollow = 0.8f;
  float m_bookGlowScale = 1.0f;
  std::string m_magicBookStatus = "(no attempt yet)";

  unsigned int m_seed = 0;
};
