#include "core/window_state.hpp"
#include "states/maze_state.hpp"
#include "states/death_state.hpp"
#include "states/entrance_rules.hpp"
#include "states/overworld_state.hpp"
#include "render/theme.hpp"
#include "items/item_database.hpp"
#include "world/item_spawner.hpp"
#include <algorithm>
#include <cmath>
#include "core/asset_load.hpp"
#include "render/view_bounds.hpp"
#include "core/debug_log.hpp"

MazeState::MazeState(Run &run, UIManager &uiManager,
                     DevPanel &devPanel, CaptureSink *capture,
                     float blitScale, Arrival arrival)
    : m_uiManager(uiManager), m_devPanel(devPanel), m_capture(capture),
      m_run(run), m_underworld(run.underworld()), m_maze(m_underworld.maze()),
      m_player(run.player), m_arrival(arrival), m_totalTime(0.0f) {
  m_renderSettings.blitScale = blitScale;
}

MazeState::~MazeState() {}

void MazeState::placePlayer() {
  Vector2 pos = m_underworld.spawnPosition();
  AreaState area = AreaState::ROOM;
  const float cell = (float)m_maze.getCellSize();
  auto middleOf = [&](int x, int y) {
    return Vector2{x * cell + cell / 2.0f, y * cell + cell / 2.0f};
  };
  if (m_arrival.at == Arrival::At::TILE) {
    pos = middleOf(m_arrival.x, m_arrival.y);
    if (m_maze.getCell(m_arrival.x, m_arrival.y) == Maze::CELL_CORRIDOR)
      area = AreaState::CORRIDOR;
  } else if (m_arrival.at == Arrival::At::ENTRANCE) {
    const Landing &l = m_underworld.landings()[m_arrival.entrance];
    pos = middleOf(l.x, l.y);
    m_travel.begin(Travel::Half::ARRIVING, true,
                   m_run.overworld().entrances()[m_arrival.entrance].type,
                   m_arrival.entrance, pos,
                   l.exitX < 0 ? pos : middleOf(l.exitX, l.exitY));
    m_run.wentDown(m_arrival.entrance);
  }
  // Place, never rebuild: the player belongs to the Run, bag and all.
  m_player.teleport(pos, area);
  // Unarmed, he can only run - so there is always a bat not far off.
  if (!m_player.hasIngredient(ItemType::BAT)) {
    m_underworld.leaveBatNear(m_maze.toGridX(pos.x), m_maze.toGridY(pos.y));
    if (!m_run.saidUnarmed && m_arrival.at != Arrival::At::TILE) {
      m_run.saidUnarmed = true;
      m_uiManager.say("I've nothing to defend myself with. I should check the cupboards.", 7.0f);
    }
  }
  m_devPanel.setSeed(m_run.seed);
  markMapsDirty(); // the maze may have shifted since it was last drawn
}

void MazeState::shiftZones() {
  m_underworld.shiftZones();
  markMapsDirty();
}

void MazeState::markMapsDirty() {
  m_devPanel.markMapDirty();
  m_uiManager.markMagicBookMapDirty();
}

// The cupboard is the maze's and the panel over it is the UI's, and both
// outlive this state - so an open one is shut on the way out.
void MazeState::closeCupboard() {
  if (!m_uiManager.isCupboardInventoryOpen())
    return;
  m_maze.setItemState(m_uiManager.getOpenedCupboardX(),
                      m_uiManager.getOpenedCupboardY(), 0);
  m_uiManager.closeCupboard();
}

void MazeState::onEnter() {
  // 1. Load Textures
  m_renderer.loadTextures();
  m_itemRenderer.loadTextures();
  m_playerRenderer.loadTextures();
  m_entranceRenderer.loadTextures();
  m_mobRenderer.loadTextures();

  // 2. Place the player. The maze itself is the Run's, already built.
  placePlayer();

  // 3. Initialize Camera (canvas space; see core/viewport.hpp)
  m_canvas = Viewport::canvasFor(GetScreenWidth(), GetScreenHeight(),
                                 m_renderSettings.blitScale);
  m_camera = {};
  m_camera.target = m_player.getPosition();
  m_camera.offset = m_canvas.center();
  m_camera.rotation = 0.0f;
  m_camera.zoom = 1.0f;

  // 5. Load Shaders
  m_tripShader = assets::loadShader(0, "assets/magic_trip.fs", "MazeState");
  m_tripTimeLoc = GetShaderLocation(m_tripShader, "time");
  m_tripStrengthLoc = GetShaderLocation(m_tripShader, "strength");
  m_screenTarget = LoadRenderTexture(m_canvas.width, m_canvas.height);
}

void MazeState::onExit() {
  closeCupboard();
  UnloadRenderTexture(m_screenTarget);
  UnloadShader(m_tripShader);
}

// Over a map the action key puts the map away. A cupboard he faces or a way up
// beside him comes before whatever lies at his feet.
InputState MazeState::readInput(InputState in) const {
  if (m_dying >= 0.0f)
    return {};
  if (m_uiManager.isFullscreenMapOpen()) {
    in.use = in.use || in.action;
    in.action = false;
  }
  const Vector2 pos = m_player.getPosition();
  const bool wayUp =
      m_player.getAreaState() == AreaState::ROOM &&
      m_underworld.landingBeside(m_maze.toGridX(pos.x), m_maze.toGridY(pos.y)) >= 0;
  return resolveAction(in, wayUp || m_focusedCupboardX != -1, m_player, m_maze);
}

void MazeState::answerDevPanel() {
  if (m_devPanel.triggerSwitchWorld()) {
    m_devPanel.clearSwitchWorld();
    requestState(std::make_unique<OverworldState>(
        m_run, m_uiManager, m_devPanel, m_capture, m_renderSettings.blitScale));
  }
  if (m_devPanel.triggerKit()) {
    m_devPanel.clearKit();
    giveKit(m_player);
  }
  if (m_devPanel.triggerTicTacToeRegen()) {
    shiftZones();
    m_devPanel.clearTicTacToeRegen();
  }
  // Force a book, bypassing the whole ritual.
  if (m_devPanel.triggerMagicBookSpawn()) {
    m_devPanel.clearMagicBookSpawn();
    attemptMagicBookSpawn();
  }
  if (m_devPanel.triggerForceTrip()) {
    m_devPanel.clearForceTrip();
    m_player.debugForceTrip(60.0f);
    debuglog::log("TRIP", "forced full trip for 60s");
  }
  if (m_devPanel.triggerEndTrip()) {
    m_devPanel.clearEndTrip();
    m_player.debugEndTrip();
    debuglog::log("TRIP", "trip ended by debug panel");
  }

  auto jumpTo = [&](int tx, int ty) {
    if (!m_maze.nearestOpenCell(tx, ty, 16))
      return;
    const float cell = (float)m_maze.getCellSize();
    m_player.teleport({tx * cell + cell / 2.0f, ty * cell + cell / 2.0f},
                      m_maze.getCell(tx, ty) == Maze::CELL_CORRIDOR
                          ? AreaState::CORRIDOR
                          : AreaState::ROOM);
    debuglog::log("DEV", "teleported to (%d, %d)", tx, ty);
  };
  // Minimap click. Walls snap to the nearest floor.
  if (m_devPanel.triggerTeleport()) {
    m_devPanel.clearTeleport();
    jumpTo(m_devPanel.teleportX(), m_devPanel.teleportY());
  }
  using Jump = DevPanel::MobJump;
  const Jump jump = m_devPanel.takeMobJump();
  if (jump != Jump::NONE) {
    const Mob *nearest = nullptr;
    float best = 0.0f;
    for (const Mob &mob : m_run.mobs.all()) {
      const bool wanted = jump == Jump::PALE_GIANT   ? mob.type == MobType::PALE_GIANT
                          : jump == Jump::HOODED_ONE ? mob.type == MobType::HOODED_ONE
                                                     : isDark(mob.type) == (jump == Jump::DARK);
      const Vector2 d = Mobs::between(m_maze, m_player.getPosition(), mob.body.pos);
      const float far = d.x * d.x + d.y * d.y;
      // Not the room he is standing in, so that pressing it again moves on.
      if (wanted && far > 400.0f * 400.0f && (!nearest || far < best)) {
        nearest = &mob;
        best = far;
      }
    }
    if (nearest)
      jumpTo(m_maze.toGridX(nearest->body.pos.x) - 4, m_maze.toGridY(nearest->body.pos.y));
  }
}

void MazeState::updateFight(float dt, const InputState &pressed, bool placing) {
  InputState in = pressed;
  if (m_effects.frozen()) {
    m_late.pickup |= in.pickup;
    m_late.door1 |= in.door1;
    m_late.door2 |= in.door2;
    return;
  }
  in.pickup |= m_late.pickup;
  in.door1 |= m_late.door1;
  in.door2 |= m_late.door2;
  m_late = {};

  const bool free = !m_uiManager.isInventoryOpen() &&
                    !m_uiManager.isFullscreenMapOpen() && m_dying < 0.0f;
  fight(m_player, m_uiManager, in,
        GetScreenToWorld2D(windowToCanvas(in.mouse), m_camera),
        free && !placing, dt, m_keptClick);
  m_player.update(m_maze, dt, in, free);
  hearPlayer(m_run, dt);
  m_playerRenderer.update(dt, m_player);
  m_run.mobs.update(dt, m_underworld, m_run.seed, m_player);
  for (const Impact &hit : m_run.mobs.takeImpacts()) {
    m_effects.take(hit);
    hearImpact(hit);
  }
  for (SoundCue &cue : m_run.mobs.takeSounds())
    m_run.sounds.push_back(std::move(cue));
}

// A blow is two sounds at once: the weight of it, and what it broke.
void MazeState::hearImpact(const Impact &hit) {
  const Vector2 from = Mobs::between(m_maze, m_player.getPosition(), hit.pos);
  auto hear = [&](const char *cue, float pitch = 1.0f) {
    m_run.sounds.push_back({cue, from, pitch});
  };
  switch (hit.kind) {
  case Impact::Kind::HIT:
    hear("bat_thud");
    hear("bat_crack");
    break;
  case Impact::Kind::KILL:
    hear("bat_thud", 0.85f);
    hear("bat_kill");
    break;
  case Impact::Kind::BOSS_KILL:
    hear("bat_thud", 0.7f);
    hear("boss_kill", 0.8f);
    break;
  case Impact::Kind::PLAYER_HURT:
    hear("player_hurt");
    break;
  case Impact::Kind::SLAM:
    hear("slam_thud", 0.8f);
    hear("slam_rubble", 0.8f);
    break;
  case Impact::Kind::BOLT:
    hear("bolt_burst");
    break;
  }
}

void MazeState::update(float dt, const InputState &pressed) {
  runDevClock(m_run, m_devPanel, true);
  if (pressed.toggleFullscreen) {
    toggleFullscreen();
  }
  answerDevPanel();
  const InputState in = readInput(pressed);

  if (m_renderSettings.lightSettingsChanged) {
    m_renderer.updateLightSettings(m_renderSettings.lightConeAngle,
                                   m_renderSettings.lightFadeStrength,
                                   m_renderSettings.lightSizeScale);
    m_renderSettings.lightSettingsChanged = false;
  }

  if (!m_travel.active()) {
    useWayUp(in);
  }
  if (m_travel.active()) {
    updateTravel(dt);
  } else {
    const bool placing = m_isDroppingItem;
    handleInput(in);
    updateFight(dt, in, placing);
  }
  m_effects.update(dt);
  if (m_devPanel.untouchable())
    m_player.vitals().health = 1.0f;

  int playerGridX = m_maze.toGridX(m_player.getPosition().x);
  int playerGridY = m_maze.toGridY(m_player.getPosition().y);
  if (m_travel.active()) {
    // On a ladder he is over a wall cell; he still sees the room below him.
    const Landing &l = m_underworld.landings()[m_travel.entrance()];
    playerGridX = l.x;
    playerGridY = l.y;
  }

  m_maze.updateVisibility(playerGridX, playerGridY, m_player.getAreaState());

  // --- Cupboard Interaction Logic ---
  m_focusedCupboardX = -1;
  m_focusedCupboardY = -1;

  Vector2 lookPos = m_player.getPosition();
  switch (m_player.getFacingDirection()) {
  case FacingDirection::UP:
    lookPos.y -= 20.0f;
    break;
  case FacingDirection::DOWN:
    lookPos.y += 20.0f;
    break;
  case FacingDirection::LEFT:
    lookPos.x -= 20.0f;
    break;
  case FacingDirection::RIGHT:
    lookPos.x += 20.0f;
    break;
  }

  int lookGridX = m_maze.toGridX(lookPos.x);
  int lookGridY = m_maze.toGridY(lookPos.y);

  if (m_maze.getItem(lookGridX, lookGridY) == ItemType::CUPBOARD) {
    bool wallAbove =
        m_maze.getCell(lookGridX, lookGridY - 1) == Maze::CELL_WALL;
    bool wallRight =
        m_maze.getCell(lookGridX + 1, lookGridY) == Maze::CELL_WALL;
    bool wallLeft = m_maze.getCell(lookGridX - 1, lookGridY) == Maze::CELL_WALL;

    bool canAccess = false;
    if (wallAbove) {
      canAccess = (m_player.getFacingDirection() == FacingDirection::UP);
    } else if (wallRight) {
      canAccess = (m_player.getFacingDirection() == FacingDirection::RIGHT);
    } else if (wallLeft) {
      canAccess = (m_player.getFacingDirection() == FacingDirection::LEFT);
    }

    if (canAccess) {
      m_focusedCupboardX = lookGridX;
      m_focusedCupboardY = lookGridY;
      if (!m_uiManager.isCupboardInventoryOpen()) {
        m_uiManager.showPopup("Press E to search the cupboard",
                              PopupType::SUBTLE_BOTTOM, 0.5f);
      }
    }
  }

  if (m_focusedCupboardX == -1 && m_uiManager.isCupboardInventoryOpen()) {
    closeCupboard();
    if (m_uiManager.isInventoryOpen()) {
      m_uiManager.toggleInventory();
    }
  }

  // Integer target + integer offset + zoom 1.0 = every tile lands on whole
  // canvas texels, which the integer blit then preserves.
  m_canvas = Viewport::canvasFor(GetScreenWidth(), GetScreenHeight(),
                                 m_renderSettings.blitScale);
  const Vector2 shake = m_effects.cameraOffset();
  m_camera.target = {std::round(m_player.getPosition().x) + shake.x,
                     std::round(m_player.getPosition().y) + shake.y};
  m_camera.zoom = 1.0f;
  m_camera.offset = {std::floor(m_canvas.width / 2.0f),
                     std::floor(m_canvas.height / 2.0f)};

  // --- Popups Logic (via UIManager) ---
  if (m_player.getAreaState() == AreaState::CORRIDOR &&
      !m_run.saidDarkCorridor) {
    m_run.saidDarkCorridor = true;
    m_uiManager.showPopup("Dam it's dark in the corridor",
                          PopupType::BOXED_BOTTOM, 4.0f);
  }

  updateRadiation(dt, playerGridX, playerGridY);
  if (!m_player.vitals().dead()) {
    m_run.mood.below = true;
    m_run.mood.radiated = m_inRadiationZone;
    m_run.mood.flicker = m_radiationDarknessAlpha;
    m_run.mobs.tell(m_maze, m_player, m_run.mood);
  }
  answerPlayerEvents();

  if (m_maze.isMagicBookSpawned() && !m_devPanel.isMagicBookPinned() &&
      m_player.getMushroomEffectStrength() < 1.0f) {
    debuglog::log("BOOK", "despawned - trip strength fell below 1.0");
    m_maze.despawnMagicBook();
    m_devPanel.setMagicBookStatus("despawned: trip strength fell below 1.0");
    markMapsDirty();
  }

  if (m_player.vitals().dead()) {
    if (m_dying < 0.0f) {
      debuglog::log("DEATH", "day %d, %d kills, killed by %s", m_run.calendar.day(),
                    m_run.mobs.kills(), m_player.lastHarm());
      m_run.sounds.push_back({"player_die"});
      closeCupboard();
      if (m_uiManager.isInventoryOpen())
        m_uiManager.toggleInventory();
    }
    m_dying = std::max(0.0f, m_dying) + dt;
    m_playerRenderer.setPose(dyingPose(m_dying));
    if (m_dying >= kDyingSeconds)
      requestState(std::make_unique<DeathState>(m_run, m_capture));
  }

  m_totalTime += dt;
  m_uiManager.update(dt);
}

void MazeState::updateRadiation(float dt, int x, int y) {
  const bool currentlyInRadiation = m_maze.getRadiationLevel(x, y) > 0;
  if (currentlyInRadiation && !m_travel.active() && !m_player.vitals().dead())
    m_player.hurt(dt / Vitals::kRadiationSeconds, "radiation");
  if (currentlyInRadiation && !m_inRadiationZone) {
    m_inRadiationZone = true;
    m_uiManager.showPopup("Radiation!", PopupType::HEADER_GREEN, 3.0f);
  } else if (!currentlyInRadiation && m_inRadiationZone) {
    m_inRadiationZone = false;
  }

  // --- Radiation Flicker Logic ---
  std::mt19937 &flickerRng = m_run.streams.radiationFlicker;
  if (currentlyInRadiation) {
    m_radiationFlickerTimer += dt;
    if (m_radiationFlickerTimer > m_radiationNextFlickerTime) {
      float flickerDuration = 2.0f;
      float t = m_radiationFlickerTimer - m_radiationNextFlickerTime;
      if (t < flickerDuration) {
        float envelope = sinf((t / flickerDuration) * PI);
        float jitter = ((float)rng::range(flickerRng, 0, 100) / 100.0f) * 0.4f;
        m_radiationDarknessAlpha = envelope * 0.7f + jitter * envelope;
        if (m_radiationDarknessAlpha > 0.98f)
          m_radiationDarknessAlpha = 0.98f;
        if (m_radiationDarknessAlpha < 0.0f)
          m_radiationDarknessAlpha = 0.0f;
      } else {
        m_radiationDarknessAlpha = 0.0f;
        m_radiationFlickerTimer = 0.0f;
        m_radiationNextFlickerTime = (float)rng::range(flickerRng, 350, 550) / 100.0f;
      }
    } else {
      m_radiationDarknessAlpha = 0.0f;
    }
  } else {
    if (m_radiationDarknessAlpha > 0.0f) {
      m_radiationDarknessAlpha -= dt * 2.0f;
      if (m_radiationDarknessAlpha < 0.0f)
        m_radiationDarknessAlpha = 0.0f;
    }
    m_radiationFlickerTimer = 0.0f;
    m_radiationNextFlickerTime = (float)rng::range(flickerRng, 350, 550) / 100.0f;
  }
}

void MazeState::answerPlayerEvents() {
  auto openMap = [&](int id) {
    m_uiManager.openFullscreenMap(id);
    if (m_uiManager.isInventoryOpen())
      m_uiManager.toggleInventory();
  };
  for (PlayerEvent event : m_player.takeEvents()) {
    switch (event) {
    case PlayerEvent::TRIP_FULL:
      if (m_player.hasPickedUpMagicBook()) {
        debuglog::log("BOOK", "skipped - already picked up this run");
        m_devPanel.setMagicBookStatus("skipped: book already picked up");
      } else if (rng::range(m_run.streams.magicBook, 0, 2) != 0) { // 33% chance
        debuglog::log("BOOK", "skipped - lost the 1-in-3 roll");
        m_devPanel.setMagicBookStatus("skipped: lost the 1-in-3 roll");
      } else {
        attemptMagicBookSpawn();
      }
      break;
    case PlayerEvent::MAP_CRAFTED:
      m_uiManager.markMapDrawn(m_player.getLastConsumedMapId(), m_maze,
                               m_maze.toGridX(m_player.getPosition().x),
                               m_maze.toGridY(m_player.getPosition().y),
                               knownEntrances());
      break;
    case PlayerEvent::MAP_OPENED:
      openMap(m_player.getLastConsumedMapId());
      break;
    case PlayerEvent::BOOK_OPENED:
      openMap(-1);
      break;
    case PlayerEvent::PASSED_OUT: {
      const auto &rooms = m_maze.getRooms();
      if (!rooms.empty()) {
        const auto &room =
            rooms[rng::range(m_run.streams.passOut, 0, (int)rooms.size() - 1)];
        const float cell = (float)m_maze.getCellSize();
        m_player.teleport({(room.x + room.width / 2.0f) * cell,
                           (room.y + room.height / 2.0f) * cell},
                          AreaState::ROOM);
      }
      m_uiManager.showPopup("What a trip, where am I?", PopupType::BOXED_BOTTOM, 4.0f);
      break;
    }
    default:
      showPlayerEvent(event, m_uiManager);
      break;
    }
  }
}

// A map is a drawing of what he knew at the time: an entrance found later
// is not added to it.
std::vector<MapMark> MazeState::knownEntrances() const {
  std::vector<MapMark> out;
  const auto &above = m_run.overworld().entrances();
  const auto &below = m_underworld.landings();
  for (size_t i = 0; i < above.size() && i < below.size(); ++i)
    if (above[i].discovered)
      out.push_back({below[i].x, below[i].y, below[i].exitX >= 0});
  return out;
}

void MazeState::updateTravel(float dt) {
  m_travel.tick(dt);
  applyTravel(m_travel, m_player, m_playerRenderer, dt);
  if (!m_travel.finished())
    return;
  if (m_travel.leaving()) {
    // Swapped in by Application after this frame, while the screen is black.
    requestState(std::make_unique<OverworldState>(
        m_run, m_uiManager, m_devPanel, m_capture, m_renderSettings.blitScale,
        Arrival::through(m_travel.entrance())));
    return;
  }
  if (m_travel.type() == EntranceType::SINKHOLE) {
    m_player.hurt(Vitals::kFallDamage, "the fall");
    m_uiManager.say("Ouch. There's no climbing back up that.");
  }
  m_travel.end();
}

// A cupboard the player is facing comes first: it uses the same key.
void MazeState::useWayUp(const InputState &in) {
  if (m_focusedCupboardX != -1 || m_uiManager.isInventoryOpen() ||
      m_uiManager.isFullscreenMapOpen() || m_player.isPassingOut() ||
      m_player.getAreaState() != AreaState::ROOM)
    return;
  const Vector2 pos = m_player.getPosition();
  const int i = m_underworld.landingBeside(m_maze.toGridX(pos.x), m_maze.toGridY(pos.y));
  if (i < 0)
    return;
  Entrance &e = m_run.overworld().entrances()[i];
  const EntranceType type = e.type;
  if (!in.interact) {
    m_uiManager.setPrompt(type == EntranceType::LIFT   ? "Press E to take the lift up"
                          : e.canPass()                ? "Press E to climb up"
                          : type == EntranceType::VENT ? "Press E to force the vent open"
                                                       : "Press E to push the hatch open");
    return;
  }
  switch (tryFromBelow(e, m_player, m_run.calendar.seasonCount(), m_run.streams.push)) {
  case TryResult::NEEDS_SCREWDRIVER:
    m_uiManager.say("It's screwed shut. I'd need a screwdriver.");
    return;
  case TryResult::TOO_TIRED:
    m_uiManager.say("I'm too worn out to push. I need to catch my breath.");
    return;
  case TryResult::PUSH_FAILED:
    m_uiManager.say("Argh! It won't give. I'll have to find another way out.");
    return;
  case TryResult::JAMMED:
    m_uiManager.say("It's jammed. Maybe when the season turns.");
    return;
  default:
    break; // GO_IN
  }
  int x = m_underworld.landings()[i].exitX, y = m_underworld.landings()[i].exitY;
  m_maze.nearestImage(pos, x, y);
  const float cell = (float)m_maze.getCellSize();
  m_isDroppingItem = false;
  m_travel.begin(Travel::Half::LEAVING, true, type, i, pos,
                 {x * cell + cell / 2.0f, y * cell + cell / 2.0f});
}

void MazeState::handleInput(const InputState &in) {
  if (in.toggleInventory) {
    m_uiManager.toggleInventory();
    if (!m_uiManager.isInventoryOpen()) {
      m_uiManager.setHeldSlotIndex(-1);
      if (m_uiManager.getActiveHotbarSlot() >= HOTBAR_SLOTS) {
        m_uiManager.setActiveHotbarSlot(m_uiManager.getActiveHotbarSlot() %
                                        HOTBAR_SLOTS);
      }
      closeCupboard();
    }
  }

  if (in.interact && m_focusedCupboardX != -1) {
    if (m_uiManager.isCupboardInventoryOpen()) {
      m_maze.setItemState(m_focusedCupboardX, m_focusedCupboardY, 0);
      m_uiManager.closeCupboard();
      if (m_uiManager.isInventoryOpen()) {
        m_uiManager.toggleInventory();
      }
    } else {
      m_maze.setItemState(m_focusedCupboardX, m_focusedCupboardY, 1);
      m_uiManager.openCupboard(m_focusedCupboardX, m_focusedCupboardY);
      if (!m_uiManager.isInventoryOpen()) {
        m_uiManager.toggleInventory();
      }
    }
  }

  // Mouse input for the inventory, cupboard and crafting panels. It runs here,
  // in the input phase, so that render() can stay read-only - the UI used to
  // resolve clicks mid-draw.
  m_uiManager.handleInventoryInput(m_player, m_maze, in);
  m_uiManager.handleSlotNavigation(in);

  const int selected = m_uiManager.getActiveHotbarSlot();
  if (in.heal && !m_uiManager.isFullscreenMapOpen() &&
      isHealing(m_player.getInventory()[selected].type))
    m_player.consumeItem(selected);
  if (in.use) {
    if (m_uiManager.isFullscreenMapOpen()) {
      m_uiManager.closeFullscreenMap();
    } else {
      m_player.consumeItem(m_uiManager.getActiveHotbarSlot());
    }
  }

  if (in.place && !m_uiManager.isInventoryOpen()) {
    if (m_isDroppingItem) {
      m_isDroppingItem = false;
    } else {
      ItemType activeType =
          m_player.getInventory()[m_uiManager.getActiveHotbarSlot()].type;
      if (activeType != ItemType::NONE) {
        if (ItemDatabase::getDef(activeType).isPlaceable) {
          m_isDroppingItem = true;
        } else {
          m_uiManager.showPopup("Item cannot be placed",
                                PopupType::SUBTLE_BOTTOM, 2.0f);
        }
      }
    }
  }

  if (m_isDroppingItem && in.mouseLeftPressed) {
    Vector2 mouseWorld = GetScreenToWorld2D(windowToCanvas(in.mouse), m_camera);
    int gridX = m_maze.toGridX(mouseWorld.x);
    int gridY = m_maze.toGridY(mouseWorld.y);

    if (m_maze.getItem(gridX, gridY) == ItemType::NONE) {
      int cellType = m_maze.getCell(gridX, gridY);
      if (cellType == Maze::CELL_ROOM || cellType == Maze::CELL_CORRIDOR) {
        if (m_maze.isVisible(gridX, gridY)) {
          m_maze.setItem(
              gridX, gridY,
              m_player.getInventory()[m_uiManager.getActiveHotbarSlot()].type);
          m_player.destroyItem(m_uiManager.getActiveHotbarSlot());
          m_isDroppingItem = false;
        } else {
          m_uiManager.showPopup("Cannot place there!", PopupType::SUBTLE_BOTTOM,
                                2.0f);
        }
      }
    }
  }
}

// ============================================================================
// computeTripFollowOffset - Make the book ride the shader's distortion
// ============================================================================
// The book is drawn after EndShaderMode() so it never warps. The table under
// it IS warped, so with no correction the book is the only stationary object
// on a swimming screen - which the eye reads as the book floating in circles.
//
// magic_trip.fs does an INVERSE uv lookup: the pixel at uv displays whatever
// lives at (uv + wave). So scene content at uv appears shifted by -wave. The
// blit uses a negative source height, flipping V, which cancels the sign on
// the vertical axis - hence -waveX but +waveY below.
//
// Evaluating the wave at the content's own uv rather than the screen uv is a
// first-order approximation, exact enough here: peak displacement is ~3% of
// the screen, well inside the range where the two agree.
// ============================================================================
Vector2 MazeState::computeTripFollowOffset() const {
  float strength = m_player.getMushroomEffectStrength();
  if (strength <= 0.0f || !m_maze.isMagicBookSpawned()) {
    return {0.0f, 0.0f};
  }

  int cellSize = m_maze.getCellSize();
  Vector2 bookWorld = {(m_maze.getMagicBookX() + 0.5f) * cellSize,
                       (m_maze.getMagicBookY() + 0.5f) * cellSize};
  Vector2 screen = GetWorldToScreen2D(bookWorld, m_camera);

  // The shader's UVs run over the canvas texture, so normalise by the canvas.
  float w = (float)m_canvas.width;
  float h = (float)m_canvas.height;
  if (w <= 0.0f || h <= 0.0f) {
    return {0.0f, 0.0f};
  }

  float u = screen.x / w;
  float v = 1.0f - (screen.y / h); // V is flipped by the render-texture blit
  float t = m_totalTime;

  // These four terms must mirror assets/magic_trip.fs exactly.
  float waveX = sinf(v * 10.0f + t * 2.5f) * 0.01f * strength +
                sinf(u * 3.0f - t * 1.5f) * 0.02f * strength;
  float waveY = cosf(u * 12.0f + t * 2.0f) * 0.015f * strength +
                cosf(v * 4.0f + t * 1.2f) * 0.02f * strength;

  float follow = m_devPanel.getBookTripFollow();
  float zoom = m_camera.zoom != 0.0f ? m_camera.zoom : 1.0f;

  // UV -> screen pixels -> world units (BeginMode2D scales by zoom).
  return {(-waveX * w * follow) / zoom, (waveY * h * follow) / zoom};
}

// ============================================================================
// attemptMagicBookSpawn - Single entry point for placing the magic book
// ============================================================================
// Both the mushroom-trip path and the debug button funnel through here so the
// outcome is reported identically. The status string is the diagnostic that
// tells a blank screen apart from a failed placement.
void MazeState::attemptMagicBookSpawn() {
  int gridX = m_maze.toGridX(m_player.getPosition().x);
  int gridY = m_maze.toGridY(m_player.getPosition().y);

  ItemSpawner::BookSpawnResult result =
      ItemSpawner(m_run.streams.magicBook)
          .spawnMagicBookOfMaps(m_maze, gridX, gridY);

  if (result == ItemSpawner::BookSpawnResult::SPAWNED) {
    debuglog::log("BOOK", "SPAWNED at (%d, %d), player at (%d, %d)",
                  m_maze.getMagicBookX(), m_maze.getMagicBookY(), gridX, gridY);
    m_devPanel.setMagicBookStatus(
        TextFormat("SPAWNED at (%d, %d), player at (%d, %d)",
                   m_maze.getMagicBookX(), m_maze.getMagicBookY(), gridX,
                   gridY));
    // The debug map draws a purple marker at the book's cell - that marker is
    // the bisector: visible on the map but absent on screen means the bug is
    // in the renderer, not the spawner.
    markMapsDirty();
  } else {
    debuglog::log("BOOK", "FAILED - no table within 20 tiles of (%d, %d)",
                  gridX, gridY);
    m_devPanel.setMagicBookStatus(TextFormat(
        "FAILED: no table within 20 tiles of (%d, %d)", gridX, gridY));
  }
}

void MazeState::render(const InputState &in) {
  if (m_screenTarget.texture.width != m_canvas.width ||
      m_screenTarget.texture.height != m_canvas.height) {
    UnloadRenderTexture(m_screenTarget);
    m_screenTarget = LoadRenderTexture(m_canvas.width, m_canvas.height);
  }

  if (m_renderSettings.flashlightEnabled) {
    m_renderer.buildLightMask(m_player.getPosition(), m_camera, m_canvas,
                              m_player.getAreaState(),
                              m_player.getFacingDirection());
  }

  BeginTextureMode(m_screenTarget);
  ClearBackground(theme::ground);

  BeginMode2D(m_camera);
  m_renderer.render(m_maze, m_camera, m_canvas, m_player.getAreaState(),
                    m_renderSettings.showGenerationZones);
  m_mobRenderer.bind(m_run.mobs, m_maze, m_player);
  m_mobRenderer.drawFlat();
  // Everything that stands on the floor, drawn back to front by base Y. The
  // player is pushed first so that on an exact tie the furniture wins, as it
  // did under the old fixed layers.
  ViewBounds view = ViewBounds::fromCamera(m_maze, m_camera, m_canvas);
  m_drawQueue.begin(view.minBaseY(grid::CELL), view.maxBaseY(grid::CELL));
  m_playerRenderer.collect(m_player, m_drawQueue);
  m_itemRenderer.collect(m_maze, m_camera, m_canvas, m_player.getAreaState(),
                         m_drawQueue);
  m_entranceRenderer.setInUse(m_travel.active() ? m_travel.entrance() : -1,
                              m_travel.liftDoors());
  m_entranceRenderer.collect(m_underworld, m_camera, m_player.getAreaState(),
                             m_drawQueue);
  m_mobRenderer.collect(m_drawQueue);
  m_drawQueue.flush();
  m_mobRenderer.drawBolts();
  m_effects.draw();
  EndMode2D();

  // The flicker darkens by MULTIPLYING the scene by (1 - alpha), under the
  // torch mask. An alpha-blended rectangle also lowered the canvas's own
  // alpha (a^2 + (1 - a), ~0.75 mid-pulse), so the blit let the window's
  // clear colour show through and the dark flashed grey. An opaque multiply
  // leaves canvas alpha at 1 and keeps black black.
  if (m_radiationDarknessAlpha > 0.0f) {
    unsigned char keep =
        (unsigned char)std::lround(255.0f * (1.0f - m_radiationDarknessAlpha));
    BeginBlendMode(BLEND_MULTIPLIED);
    DrawRectangle(0, 0, m_canvas.width, m_canvas.height,
                  Color{keep, keep, keep, 255});
    EndBlendMode();
  }

  if (m_renderSettings.flashlightEnabled &&
      m_player.getAreaState() == AreaState::CORRIDOR) {
    m_renderer.drawLightMask(m_canvas);
    BeginMode2D(m_camera);
    m_mobRenderer.drawEyes();
    m_mobRenderer.drawBolts();
    EndMode2D();
  }
  EndTextureMode();
  if (m_capture) {
    m_capture->onSceneReady(m_screenTarget);
  }

  BeginDrawing();
  ClearBackground(theme::ground);

  float tripStrength = m_player.getMushroomEffectStrength();
  if (tripStrength > 0.0f) {
    SetShaderValue(m_tripShader, m_tripTimeLoc, &m_totalTime,
                   SHADER_UNIFORM_FLOAT);
    SetShaderValue(m_tripShader, m_tripStrengthLoc, &tripStrength,
                   SHADER_UNIFORM_FLOAT);
    BeginShaderMode(m_tripShader);
  }

  // canvas * blitScale covers the window exactly, or bleeds less than one
  // canvas pixel past an edge that did not divide - see core/viewport.hpp.
  const float scale = m_renderSettings.blitScale;
  Rectangle sourceRec = {0.0f, 0.0f, (float)m_screenTarget.texture.width,
                         -(float)m_screenTarget.texture.height};
  Rectangle destRec = {0.0f, 0.0f, m_canvas.width * scale,
                       m_canvas.height * scale};
  DrawTexturePro(m_screenTarget.texture, sourceRec, destRec,
                 Vector2{0.0f, 0.0f}, 0.0f, WHITE);

  if (tripStrength > 0.0f) {
    EndShaderMode();
  }

  // Overlay layer (exempt from main shader). We are in WINDOW space now, so
  // the scene camera is rescaled: same target, offset and zoom multiplied by
  // the blit scale, which lands world points exactly where the blit put them.
  Camera2D windowCamera = m_camera;
  windowCamera.offset = {m_camera.offset.x * scale, m_camera.offset.y * scale};
  windowCamera.zoom = scale;
  Viewport window{GetScreenWidth(), GetScreenHeight()};
  BeginMode2D(windowCamera);
  m_itemRenderer.renderMagicBookOverlay(m_maze, windowCamera, window,
                                        m_player.getAreaState(),
                                        computeTripFollowOffset(),
                                        m_devPanel.getBookGlowScale(),
                                        m_totalTime);
  EndMode2D();

  m_effects.drawHurt(m_player.vitals().health);
  drawBlackout(m_player, m_travel);
  drawDying(m_dying);

  // Hand off UI rendering to UIManager, then the debug panel. ImGui must own
  // the last draw of the frame, so the overlay goes after the game UI.
  m_uiManager.render(m_player, m_maze, m_itemRenderer, m_isDroppingItem,
                     m_totalTime, in);
  m_devPanel.render(m_player, m_underworld, m_run.overworld(), m_run.calendar,
                    m_renderSettings, m_uiManager.getUIScale());

  if (m_capture) {
    m_capture->onFrameReady();
  }
  EndDrawing();
}

void MazeState::snapshot(Telemetry &out) const {
  m_run.snapshotClock(out);
  const Vector2 pos = m_player.getPosition();
  out.playerWorldPos = pos;
  out.playerCellX = m_maze.toGridX(pos.x);
  out.playerCellY = m_maze.toGridY(pos.y);
  out.areaState =
      m_player.getAreaState() == AreaState::ROOM ? "ROOM" : "CORRIDOR";
  snapshotPlayer(m_player, m_travel, out);
  out.entrancesUnlocked = m_run.entrancesUnlocked();
  out.stirDay = m_run.stirDay;
  out.entryDay = m_run.entryDay;
  out.entrances.clear();
  for (size_t i = 0; i < m_underworld.landings().size(); ++i) {
    const Landing &l = m_underworld.landings()[i];
    out.entrances.push_back(
        {entranceId(m_run.overworld().entrances()[i].type), l.x, l.y, false,
         false, shutId(m_run.overworld().entrances()[i].shut)});
  }

  const Vector2 topLeft = GetScreenToWorld2D({0.0f, 0.0f}, m_camera);
  const Vector2 bottomRight = GetScreenToWorld2D(m_canvas.size(), m_camera);
  out.cameraTarget = m_camera.target;
  out.cameraZoom = m_camera.zoom;
  out.cameraRect = {topLeft.x, topLeft.y, bottomRight.x - topLeft.x,
                    bottomRight.y - topLeft.y};
  out.canvasW = m_canvas.width;
  out.canvasH = m_canvas.height;
  out.blitScale = m_renderSettings.blitScale;

  out.inventoryOpen = m_uiManager.isInventoryOpen();
  out.cupboardOpen = m_uiManager.isCupboardInventoryOpen();
  out.fullscreenMapOpen = m_uiManager.isFullscreenMapOpen();

  // Exactly the cells the canvas shows - no cull margin - filtered by the
  // same rule ItemRenderer uses, so "visible" means "would have been drawn".
  out.visibleItems.clear();
  const int cell = m_maze.getCellSize();
  const int x0 = (int)std::floor(topLeft.x / cell);
  const int x1 = (int)std::ceil(bottomRight.x / cell);
  const int y0 = (int)std::floor(topLeft.y / cell);
  const int y1 = (int)std::ceil(bottomRight.y / cell);
  for (int y = y0; y <= y1; ++y) {
    for (int x = x0; x <= x1; ++x) {
      ItemType item = m_maze.getItem(x, y);
      if (item != ItemType::NONE &&
          isCellRenderable(m_maze, x, y, m_player.getAreaState())) {
        out.visibleItems.push_back({x, y, itemTypeId(item)});
      }
    }
  }

  out.kills = m_run.mobs.kills();
  out.bolts = (int)m_run.mobs.bolts().size();
  out.mobs.clear();
  for (const Mob &mob : m_run.mobs.all()) {
    const Vector2 d = Mobs::between(m_maze, m_camera.target, mob.body.pos);
    if (std::abs(d.x) < m_canvas.width / 2.0f && std::abs(d.y) < m_canvas.height / 2.0f)
      out.mobs.push_back({mobDef(mob.type).id, mobStateId(mob.state),
                          m_maze.toGridX(mob.body.pos.x), m_maze.toGridY(mob.body.pos.y),
                          mob.body.area == AreaState::ROOM, mob.health});
  }

  out.mazeWidth = m_maze.getWidth();
  out.mazeHeight = m_maze.getHeight();
  out.nonWallCount = m_maze.getNonWallCount();
  out.corridorCount = m_maze.getCorridorCount();
  out.regenCount = m_underworld.shiftCount();
  out.radiationLevel = m_maze.getRadiationLevel(out.playerCellX, out.playerCellY);
  out.radiationDarkness = m_radiationDarknessAlpha;
}
