#pragma once

#include "raylib.h"
#include <map>
#include <string>
#include <vector>

// ============================================================================
// Capture — how a headless run observes the game
// ============================================================================
// Two things leave the game during a scripted run: pictures and facts. Both go
// out through here, and the game never learns what is done with them.
//
//   Telemetry    - a plain value a state fills in on request. InputState is a
//                  value IN; this is the value OUT. No JSON, no file I/O in
//                  states/ - the dev/ harness serialises it however it likes.
//   CaptureSink  - the four hook points of one tick. MazeState::render
//                  calls the middle two at the only moments the canvas and
//                  the back buffer are complete; Application brackets the
//                  tick with the outer two. Null in the shipping game, so the
//                  cost is one pointer test per hook.
//
// Kept in core/ so a state depends on nothing under dev/ to be observable.
// ============================================================================

struct Telemetry {
  struct Slot {
    int slot = 0;
    std::string type; // ItemType identifier, e.g. "MUSHROOM"
    int count = 0;
  };
  struct WorldItem {
    int x = 0, y = 0;
    std::string type;
  };

  // Which state filled this in: "maze" or "overworld". The harness writes the
  // matching world section and skips the other.
  std::string world = "maze";

  // --- player ---
  Vector2 playerWorldPos = {0.0f, 0.0f};
  int playerCellX = 0, playerCellY = 0;
  std::string areaState; // "ROOM" / "CORRIDOR"
  std::string facing;    // "UP" / "DOWN" / "LEFT" / "RIGHT"
  float mushroomEffect = 0.0f;
  bool passingOut = false;
  float health = 1.0f, stamina = 1.0f; // shares of a full bar
  bool travelling = false;             // on the way through an entrance

  // --- camera, canvas space ---
  Vector2 cameraTarget = {0.0f, 0.0f};
  float cameraZoom = 1.0f;
  Rectangle cameraRect = {0, 0, 0, 0}; // world rect the canvas shows
  int canvasW = 0, canvasH = 0;
  float blitScale = 1.0f;

  // --- ui ---
  bool inventoryOpen = false;
  bool cupboardOpen = false;
  bool fullscreenMapOpen = false;

  // --- clock (both worlds) ---
  int day = 0;            // the run's day counter
  std::string season;     // seasonId
  int dayOfSeason = 0;    // 1-based
  float timeOfDay = 0.0f; // hours
  float yearDay = 0.0f;   // Calendar::yearDay
  float driftDays = 0.0f; // extra season time from being below, in days
  std::string weather = "NONE"; // weather::typeId
  float weatherStrength = 0.0f;
  bool drought = false;

  // --- world ---
  std::vector<Slot> inventory;       // occupied slots only
  std::vector<WorldItem> visibleItems; // items inside cameraRect that would draw
  int mazeWidth = 0, mazeHeight = 0;
  int nonWallCount = 0, corridorCount = 0;
  int regenCount = 0;
  int radiationLevel = 0;      // at the player's cell; > 0 arms the flicker
  float radiationDarkness = 0; // the flicker overlay's alpha this tick

  struct MobInfo {
    std::string type, state;
    int x = 0, y = 0;
    bool inRoom = true;
    float health = 0.0f;
  };
  std::vector<MobInfo> mobs; // on the canvas, seen or not
  int kills = 0;
  int bolts = 0; // in the air
  std::map<std::string, int> sounds; // every cue left so far, and how often

  std::map<std::string, float> music; // each layer's level, 0 to 1

  // --- overworld ---
  int worldSize = 0;                      // tiles across (square)
  int wrappedCellX = 0, wrappedCellY = 0; // player cell folded onto the torus
  int chunkX = 0, chunkY = 0;             // chunk holding that cell
  float height = 0.0f;                    // terrain height there (sea = 0)
  std::string biome;
  float celsius = 0.0f;                   // at the player's tile, now
  bool snow = false;                      // snow lies on the player's tile
  std::vector<WorldItem> nearbyProps;     // props within kPropRadius tiles
  int cachedChunks = 0;
  int spawnX = 0, spawnY = 0;
  static constexpr int kPropRadius = 5;

  // --- entrances: the surface ends, or where they come out below ---
  struct EntranceInfo {
    std::string type;
    int x = 0, y = 0;     // surface: footprint corner; maze: arrival cell
    bool discovered = false, opened = false; // surface only
    std::string shut = "NO"; // surface only: shutId
  };
  std::vector<EntranceInfo> entrances;
  bool entrancesUnlocked = false;
  int stirDay = -1, entryDay = -1;
};

class CaptureSink {
public:
  virtual ~CaptureSink() = default;

  // Before update(). The sink decides here whether this tick is worth
  // recording, so the two render hooks below stay cheap on every other tick.
  virtual void beginTick(int tick) = 0;

  // Inside render(), immediately after EndTextureMode(): the scene canvas is
  // complete - pre-shader, pre-UI, pure gameplay.
  virtual void onSceneReady(const RenderTexture2D &canvas) = 0;

  // Inside render(), immediately before EndDrawing(): the whole frame is in
  // the back buffer, trip shader and UI included. It is undefined after the
  // swap, which is why this cannot be done from Application.
  virtual void onFrameReady() = 0;

  // After render(), same tick. `telemetry` is whatever the state reported.
  virtual void endTick(int tick, const Telemetry &telemetry) = 0;
};
