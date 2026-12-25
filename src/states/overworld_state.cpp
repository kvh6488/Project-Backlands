#include "core/window_state.hpp"
#include "states/overworld_state.hpp"
#include "states/death_state.hpp"
#include "states/entrance_rules.hpp"
#include "states/maze_state.hpp"
#include "core/grid.hpp"
#include "core/debug_log.hpp"
#include "render/theme.hpp"
#include "render/view_bounds.hpp"
#include <cmath>

OverworldState::OverworldState(Run &run, UIManager &uiManager,
                               DevPanel &devPanel, CaptureSink *capture,
                               float blitScale,
                               Arrival arrival)
    : m_run(run), m_uiManager(uiManager), m_devPanel(devPanel),
      m_capture(capture), m_world(run.overworld()), m_player(run.player),
      m_arrival(arrival) {
  m_renderSettings.blitScale = blitScale;
  debuglog::log("ISLAND", "seed %u: %d tiles across, %zu lakes, spawn (%d, %d)",
                run.seed, m_world.getWidth(),
                m_world.island().map().lakeLevel.size(), m_world.spawnX(),
                m_world.spawnY());
  for (const Entrance &e : m_world.entrances())
    debuglog::log("ENTRANCE", "%-8s at (%d, %d), %s, %d tiles from the spawn",
                  entranceId(e.type), e.x, e.y, biomeId(m_world.biomeAt(e.x, e.y)),
                  (int)std::hypot(e.centreX() - m_world.spawnX(),
                                  e.centreY() - m_world.spawnY()));
  for (const Landmark &l : m_world.landmarks())
    debuglog::log("LANDMARK", "%-14s at (%d, %d), %s", landmarkId(l.type),
                  l.centreX(), l.centreY(),
                  l.entrance < 0 ? "by itself"
                                 : entranceId(m_world.entrances()[l.entrance].type));
}

void OverworldState::placePlayer() {
  int tx = m_world.spawnX(), ty = m_world.spawnY();
  if (m_arrival.at == Arrival::At::TILE) {
    tx = m_arrival.x;
    ty = m_arrival.y;
  } else if (m_arrival.at == Arrival::At::ENTRANCE) {
    m_run.cameUp();
    const Entrance &e = m_world.entrances()[m_arrival.entrance];
    tx = e.arriveX();
    ty = e.arriveY();
    beginTravel(Travel::Half::ARRIVING, m_arrival.entrance, middleOf(tx, ty));
  }
  // Place, never rebuild: the player belongs to the Run, bag and all.
  m_player.teleport(middleOf(tx, ty), AreaState::ROOM);
  m_devPanel.setSeed(m_run.seed);
  m_devPanel.markIslandMapDirty();
}

void OverworldState::regenerate(unsigned int seed) {
  m_run.reseed(seed); // m_world is replaced in place
  m_arrival = {}; // a dev start tile means nothing on a new island
  m_travel.end();
  placePlayer();
  debuglog::log("ISLAND", "regenerated: seed %u, spawn (%d, %d)", seed,
                m_world.spawnX(), m_world.spawnY());
  debuglog::log("SEED", "reproduce with:  Backlands.exe --seed %u --world overworld",
                seed);
}

void OverworldState::onEnter() {
  m_itemRenderer.loadTextures();
  m_playerRenderer.loadTextures();
  m_renderer.loadTextures();
  m_stepEffects.loadTextures();
  m_entranceRenderer.loadTextures();
  m_landmarkRenderer.loadTextures();
  placePlayer();
  updateCamera();
  m_screenTarget = LoadRenderTexture(m_canvas.width, m_canvas.height);
}

void OverworldState::onExit() { UnloadRenderTexture(m_screenTarget); }

// Integer target + integer offset + zoom 1.0 = every tile lands on whole
// canvas texels, which the integer blit then preserves (as in MazeState).
void OverworldState::updateCamera() {
  m_canvas = Viewport::canvasFor(GetScreenWidth(), GetScreenHeight(),
                                 m_renderSettings.blitScale);
  m_camera.target = {std::round(m_player.getPosition().x),
                     std::round(m_player.getPosition().y)};
  m_camera.zoom = 1.0f;
  m_camera.offset = {std::floor(m_canvas.width / 2.0f),
                     std::floor(m_canvas.height / 2.0f)};
}

void OverworldState::update(float dt, const InputState &pressed) {
  runDevClock(m_run, m_devPanel, false);
  const InputState in = readInput(pressed);

  if (m_devPanel.triggerSwitchWorld()) {
    m_devPanel.clearSwitchWorld();
    requestState(std::make_unique<MazeState>(m_run, m_uiManager, m_devPanel,
                                             m_capture, m_renderSettings.blitScale));
  }
  if (m_devPanel.triggerKit()) {
    m_devPanel.clearKit();
    giveKit(m_player);
  }

  if (in.toggleFullscreen) {
    toggleFullscreen();
  }

  if (m_devPanel.triggerNewIsland()) {
    m_devPanel.clearNewIsland();
    // Deterministic successor, so a chain of rerolls is reproducible.
    regenerate(noise::hash((int)m_run.seed, 1, 0x1517a4d3u) | 1u);
  }
  if (m_devPanel.triggerRemoveProp()) {
    m_devPanel.clearRemoveProp();
    // Nearest prop in a small square around the player, through the same
    // change record a felling tool will use.
    int px = m_world.toGridX(m_player.getPosition().x);
    int py = m_world.toGridY(m_player.getPosition().y);
    for (int r = 0; r <= 3; ++r) {
      bool done = false;
      for (int dy = -r; dy <= r && !done; ++dy)
        for (int dx = -r; dx <= r && !done; ++dx)
          if (std::max(std::abs(dx), std::abs(dy)) == r)
            done = m_world.removeProp(px + dx, py + dy);
      if (done) {
        m_devPanel.markIslandMapDirty();
        break;
      }
    }
  }

  // Minimap click; a tree or rock tile snaps to the nearest open one.
  if (m_devPanel.triggerTeleport()) {
    m_devPanel.clearTeleport();
    int tx = m_devPanel.teleportX(), ty = m_devPanel.teleportY();
    if (m_world.nearestOpenCell(tx, ty, 8)) {
      const float cell = (float)grid::CELL;
      m_player.teleport({tx * cell + cell / 2.0f, ty * cell + cell / 2.0f},
                        AreaState::ROOM);
      debuglog::log("DEV", "teleported to (%d, %d) %s", tx, ty,
                    biomeId(m_world.biomeAt(tx, ty)));
    }
  }

  if (!m_travel.active()) {
    updateEntrances(in);
  }
  if (m_travel.active()) {
    updateTravel(dt);
  } else {
    handleInput(in);
    const bool free = !m_uiManager.isInventoryOpen() &&
                      !m_uiManager.isFullscreenMapOpen() && m_dying < 0.0f;
    const float s = m_renderSettings.blitScale;
    fight(m_player, m_uiManager, in,
          GetScreenToWorld2D({in.mouse.x / s, in.mouse.y / s}, m_camera), free, dt,
          m_keptClick);
    m_player.update(m_world, dt, in, free);
    hearPlayer(m_run, dt);
    m_playerRenderer.update(dt, m_player);
  }
  // Polled either way, but no prints from someone climbing or falling.
  const bool footfall = m_playerRenderer.pollFootfall() && !m_travel.active();
  m_stepEffects.update(m_world, m_player, footfall, dt,
                       m_run.calendar);
  updateCamera();

  // Chunks follow the camera; everything further out is regenerated on
  // demand if the player comes back. One chunk a tick is built ahead, so
  // walking never builds several inside one frame.
  const int px = m_world.toGridX(m_player.getPosition().x);
  const int py = m_world.toGridY(m_player.getPosition().y);
  m_world.retainAround(px, py, kRetainChunks);
  m_world.prefetchAround(px, py, kPrefetchChunks, 1);

  answerPlayerEvents();
  m_run.mood.surface = !m_player.vitals().dead();
  if (m_player.vitals().dead()) {
    if (m_dying < 0.0f)
      m_run.sounds.push_back({"player_die"});
    m_dying = std::max(0.0f, m_dying) + dt;
    m_playerRenderer.setPose(dyingPose(m_dying));
    if (m_dying >= kDyingSeconds)
      requestState(std::make_unique<DeathState>(m_run, m_capture));
  }
  m_totalTime += dt;
  m_uiManager.update(dt);
}

// ----------------------------------------------------------------------------
// Entrances
// ----------------------------------------------------------------------------
void OverworldState::beginTravel(Travel::Half half, int entrance, Vector2 outside) {
  Entrance &e = m_world.entrances()[entrance];
  // Using one is finding it, even if the thought that marks a find is still
  // waiting its turn behind another popup.
  e.discovered = true;
  int x = e.x, y = e.y;
  m_world.nearestImage(outside, x, y);
  const Vector2 inside = {(x + e.centreX() - e.x) * grid::CELL,
                          (y + e.centreY() - e.y) * grid::CELL};
  m_travel.begin(half, false, e.type, entrance, outside, inside);
}

void OverworldState::updateTravel(float dt) {
  m_travel.tick(dt);
  applyTravel(m_travel, m_player, m_playerRenderer, dt);
  if (!m_travel.finished())
    return;
  if (m_travel.leaving()) {
    // Building MazeState builds the maze itself on the first trip; the screen
    // is black by now. Application swaps it in after this frame.
    requestState(std::make_unique<MazeState>(
        m_run, m_uiManager, m_devPanel, m_capture, m_renderSettings.blitScale,
        Arrival::through(m_travel.entrance())));
    return;
  }
  m_travel.end();
}

void OverworldState::updateEntrances(const InputState &in) {
  if (m_uiManager.isInventoryOpen() || m_uiManager.isFullscreenMapOpen() ||
      m_player.isPassingOut())
    return;
  const bool unlocked = m_run.entrancesUnlocked();
  if (unlocked && !m_run.saidLisa && !m_uiManager.isBottomBusy()) {
    m_run.saidLisa = true;
    m_uiManager.say("Lisa hasn't been back in a while... "
                    "maybe she got trapped down below.", 8.0f);
  }

  const Vector2 pos = m_player.getPosition();
  const int px = m_world.toGridX(pos.x), py = m_world.toGridY(pos.y);
  const int near = m_world.entranceNear(px, py, entrances::kDiscoverReach);
  if (near < 0)
    return;
  Entrance &e = m_world.entrances()[near];
  if (!e.discovered && !m_uiManager.isBottomBusy()) {
    e.discovered = true;
    m_uiManager.say("I wonder what is down there.");
  }

  if (e.type == EntranceType::SINKHOLE) {
    const int d = e.distanceTo(m_world.wrapX(px), m_world.wrapY(py));
    if (!unlocked) {
      if (in.interact && d <= 1)
        m_uiManager.say("The ground has sunk here. It's cracked right through.");
      return;
    }
    // Over the edge, not merely on the crumbling rim.
    int x = e.x, y = e.y;
    m_world.nearestImage(pos, x, y);
    const float dx = pos.x / grid::CELL - (x + 1.5f), dy = pos.y / grid::CELL - (y + 1.5f);
    if (dx * dx + dy * dy < 1.0f)
      beginTravel(Travel::Half::LEAVING, near, pos);
    return;
  }

  if (e.distanceTo(m_world.wrapX(px), m_world.wrapY(py)) > 1)
    return;
  // A vent's grille and a lift's doors are in the front.
  if (e.type != EntranceType::HATCH && m_world.wrapY(py) < e.arriveY())
    return;
  const bool goesIn = e.canPass() || e.type == EntranceType::LIFT;
  if (!in.interact) {
    const char *what = e.type == EntranceType::HATCH  ? "the hatch"
                       : e.type == EntranceType::VENT ? "the vent"
                                                      : "the lift";
    m_uiManager.setPrompt(TextFormat(goesIn && unlocked ? "Press E to go down %s"
                                                        : "Press E to open %s", what));
    return;
  }
  e.discovered = true;
  switch (tryFromAbove(e, m_player, unlocked)) {
  case TryResult::LOCKED:
    m_uiManager.say("It won't budge. I've no reason to go down there anyway.");
    break;
  case TryResult::BURIED:
    m_uiManager.say("It's buried under the snow. Not until the thaw.");
    break;
  case TryResult::FLOODED:
    m_uiManager.say("It's under water. I'll have to wait for it to drain.");
    break;
  case TryResult::NEEDS_STICK:
    m_uiManager.say("It's stuck fast. A stick might pry it open.");
    break;
  case TryResult::NEEDS_SCREWDRIVER:
    m_uiManager.say("Bolted shut. I'd need a screwdriver.");
    break;
  case TryResult::TOO_TIRED:
    m_uiManager.say("I'm too worn out to pry this open. I need to catch my breath.");
    break;
  case TryResult::OPENED:
    m_uiManager.say(e.type == EntranceType::HATCH ? "Got it. The stick is holding it open."
                                                  : "That's the cover off.");
    break;
  case TryResult::GO_IN:
    beginTravel(Travel::Half::LEAVING, near, pos);
    break;
  case TryResult::JAMMED:
  case TryResult::PUSH_FAILED:
    break; // only from below
  }
}

// Over a map the action key puts the map away; otherwise an entrance beside
// him comes before whatever lies at his feet.
InputState OverworldState::readInput(InputState in) const {
  if (m_dying >= 0.0f)
    return {};
  if (m_uiManager.isFullscreenMapOpen()) {
    in.use = in.use || in.action;
    in.action = false;
  }
  const Vector2 pos = m_player.getPosition();
  const int px = m_world.toGridX(pos.x), py = m_world.toGridY(pos.y);
  const int near = m_world.entranceNear(px, py, 1);
  return resolveAction(in, near >= 0, m_player, m_world);
}

void OverworldState::answerPlayerEvents() {
  auto openMap = [&](int id) {
    m_uiManager.openFullscreenMap(id);
    if (m_uiManager.isInventoryOpen())
      m_uiManager.toggleInventory();
  };
  for (PlayerEvent event : m_player.takeEvents()) {
    switch (event) {
    case PlayerEvent::PASSED_OUT:
      m_uiManager.say("What a trip, where am I?"); // where he fell
      break;
    case PlayerEvent::MAP_CRAFTED:
      m_player.blankMap(m_player.getLastConsumedMapId());
      m_uiManager.say("There's nothing to draw up here. I'll keep it blank.");
      break;
    case PlayerEvent::MAP_OPENED:
      openMap(m_player.getLastConsumedMapId());
      break;
    case PlayerEvent::BOOK_OPENED:
      openMap(-1);
      break;
    default:
      showPlayerEvent(event, m_uiManager);
      break;
    }
  }
}

void OverworldState::handleInput(const InputState &in) {
  if (in.toggleInventory) {
    m_uiManager.toggleInventory();
    if (!m_uiManager.isInventoryOpen()) {
      m_uiManager.setHeldSlotIndex(-1);
      m_uiManager.setActiveHotbarSlot(m_uiManager.getActiveHotbarSlot() %
                                      HOTBAR_SLOTS);
    }
  }
  m_uiManager.handleInventoryInput(m_player, m_world, in);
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
    m_uiManager.showPopup("Nothing can be placed out here yet",
                          PopupType::SUBTLE_BOTTOM, 2.0f);
  }
}

void OverworldState::render(const InputState &in) {
  if (m_screenTarget.texture.width != m_canvas.width ||
      m_screenTarget.texture.height != m_canvas.height) {
    UnloadRenderTexture(m_screenTarget);
    m_screenTarget = LoadRenderTexture(m_canvas.width, m_canvas.height);
  }

  BeginTextureMode(m_screenTarget);
  ClearBackground(theme::ocean);
  BeginMode2D(m_camera);
  m_renderer.renderTerrain(m_world, m_camera, m_canvas, m_totalTime, m_run.calendar);
  m_stepEffects.drawFlat();
  m_entranceRenderer.drawFlat(m_world, m_camera, m_run.entrancesUnlocked());

  ViewBounds view = ViewBounds::fromCamera(m_world, m_camera, m_canvas);
  // Props rooted below the screen still reach up into it.
  m_drawQueue.begin(view.minBaseY(grid::CELL),
                    view.maxBaseY(grid::CELL) +
                        OverworldRenderer::kReachBelowTiles * grid::CELL);
  m_playerRenderer.collect(m_player, m_drawQueue);
  m_stepEffects.collect(m_drawQueue);
  m_itemRenderer.collect(m_world, m_camera, m_canvas, AreaState::ROOM,
                         m_drawQueue);
  m_entranceRenderer.setInUse(m_travel.active() ? m_travel.entrance() : -1,
                              m_travel.liftDoors());
  m_entranceRenderer.collect(m_world, m_camera, m_drawQueue);
  m_landmarkRenderer.setFocus(m_player.getPosition());
  m_landmarkRenderer.collect(m_world, m_camera, m_drawQueue);
  m_renderer.setFocus(m_player.getPosition());
  m_renderer.collect(m_world, m_camera, m_canvas, m_run.calendar, m_drawQueue);
  m_drawQueue.flush();
  EndMode2D();
  EndTextureMode();
  if (m_capture) {
    m_capture->onSceneReady(m_screenTarget);
  }

  BeginDrawing();
  ClearBackground(theme::ground);
  const float scale = m_renderSettings.blitScale;
  Rectangle src = {0.0f, 0.0f, (float)m_screenTarget.texture.width,
                   -(float)m_screenTarget.texture.height};
  Rectangle dest = {0.0f, 0.0f, m_canvas.width * scale, m_canvas.height * scale};
  DrawTexturePro(m_screenTarget.texture, src, dest, {0.0f, 0.0f}, 0.0f, WHITE);

  m_weatherRenderer.draw(m_world, m_run.calendar, m_camera, m_canvas, scale,
                         m_totalTime);
  drawBlackout(m_player, m_travel);
  drawDying(m_dying);
  m_uiManager.render(m_player, m_world, m_itemRenderer, false, m_totalTime, in);
  m_devPanel.render(m_player, m_world, m_run.calendar, m_renderSettings,
                        m_uiManager.getUIScale());

  if (m_capture) {
    m_capture->onFrameReady();
  }
  EndDrawing();
}

void OverworldState::snapshot(Telemetry &out) const {
  out.world = "overworld";
  m_run.snapshotClock(out);
  const Vector2 pos = m_player.getPosition();
  out.playerWorldPos = pos;
  out.playerCellX = m_world.toGridX(pos.x);
  out.playerCellY = m_world.toGridY(pos.y);
  out.areaState = "SURFACE";
  snapshotPlayer(m_player, m_travel, out);
  out.entrancesUnlocked = m_run.entrancesUnlocked();
  out.stirDay = m_run.stirDay;
  out.entryDay = m_run.entryDay;
  out.entrances.clear();
  for (const Entrance &e : m_world.entrances())
    out.entrances.push_back({entranceId(e.type), e.x, e.y, e.discovered, e.opened,
                             shutId(e.shut)});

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
  out.cupboardOpen = false;
  out.fullscreenMapOpen = m_uiManager.isFullscreenMapOpen();
  // Items in the canvas rect; on the surface nothing hides them.
  out.visibleItems.clear();
  const int cell = m_world.getCellSize();
  const int x0 = (int)std::floor(topLeft.x / cell);
  const int x1 = (int)std::ceil(bottomRight.x / cell);
  const int y0 = (int)std::floor(topLeft.y / cell);
  const int y1 = (int)std::ceil(bottomRight.y / cell);
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x)
      if (m_world.getItem(x, y) != ItemType::NONE)
        out.visibleItems.push_back({x, y, itemTypeId(m_world.getItem(x, y))});

  out.worldSize = m_world.getWidth();
  out.wrappedCellX = m_world.wrapX(out.playerCellX);
  out.wrappedCellY = m_world.wrapY(out.playerCellY);
  out.chunkX = Overworld::chunkOf(out.wrappedCellX);
  out.chunkY = Overworld::chunkOf(out.wrappedCellY);
  out.height = m_world.heightAt(out.playerCellX, out.playerCellY);
  out.biome = biomeId(m_world.biomeAt(out.playerCellX, out.playerCellY));
  out.celsius = m_world.celsiusAt(out.playerCellX, out.playerCellY, m_run.calendar);
  out.snow = m_world.snowAt(out.playerCellX, out.playerCellY, m_run.calendar);
  out.nearbyProps.clear();
  const int r = Telemetry::kPropRadius;
  for (int y = out.playerCellY - r; y <= out.playerCellY + r; ++y)
    for (int x = out.playerCellX - r; x <= out.playerCellX + r; ++x)
      if (m_world.propAt(x, y) != PropType::NONE)
        out.nearbyProps.push_back({x, y, propId(m_world.propAt(x, y))});
  out.cachedChunks = m_world.cachedChunkCount();
  out.spawnX = m_world.spawnX();
  out.spawnY = m_world.spawnY();
}
