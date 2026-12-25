# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Project Backlands is a 2D top-down psychological horror maze game with a custom C++20 engine on Raylib 5.0 + Dear ImGui (via rlImGui). Single-player, no networking, no scripting layer — everything is C++ compiled into one executable.

Design intent lives in `docs/`: [roadmap.md](docs/roadmap.md) is the authoritative phased plan (Phases 0–3 built the maze; Phase 4 built the overworld island; Phase 5 added seasons and the day counter; Phase 5.5 moved both worlds into `Run`; Phase 6 connected them, all six stages built) and [the_wilderness_update.md](docs/the_wilderness_update.md) is the design reference for the two-world game (overworld survival hub + maze). The roadmap says what gets built when; the wilderness doc says why. Read both before adding a gameplay system — most features are already specced there.

## Build & Test

The `build/` directory is configured for **MinGW Makefiles** with g++ at `C:/ProgramData/mingw64/mingw64/bin/g++.exe` (Debug). All dependencies are pulled by `FetchContent` at configure time, so the first configure needs network access.

**Configure through the preset, never bare `cmake -S . -B build`.** `CMakePresets.json` pins the generator, both compilers and the build type, so the configure is correct even when the `cmake` first on `PATH` is Visual Studio's own (`Common7/IDE/CommonExtensions/.../cmake.exe`) — which is the usual case on this machine and, without the preset, silently corrupts the build tree (see "Generator corruption" below). VS Code's CMake Tools picks the preset up automatically.

```bash
cmake --preset mingw-debug
```

```bash
cmake --build --preset mingw-debug
```

(`cmake --build build -j` is equivalent once configured.)

**`build/` belongs to the user; agents build in `build-agent/`.** Windows locks a running `.exe`, so an agent relinking `build/` while the user plays fails at the link step and leaves a stale game. Agents use the `mingw-agent` preset (same configuration, other folder) and run from there:

```bash
cmake --preset mingw-agent && cmake --build --preset mingw-agent
```

**`build-release/` is the optimised build** (`mingw-release` preset, same compilers). Play-test and judge performance there, never in Debug: Debug runs the overworld ~2.5x slower (a chunk build is ~6 ms in Debug, ~2.3 ms optimised). Same working-directory rule as `build/`.

```bash
cmake --preset mingw-release && cmake --build --preset mingw-release
```

```bash
cd build-agent && ./Backlands.exe
```

**`build-ship/` is what a player would get** (`mingw-ship` preset): optimised, with `BACKLANDS_DEV_TOOLS=OFF`, so no debug panel, ImGui, harness, command line or tests. The `linux-debug` and `linux-sanitize` presets are CI's (see "CI" below).

Run the game — **must run with `build/` as the working directory**, because assets are loaded via relative paths like `assets/magic_trip.fs`:

```bash
cd build && ./Backlands.exe
```

Tests (Google Test, registered with CTest via `gtest_discover_tests`):

```bash
./build/BacklandsTests.exe
```

A single test or suite:

```bash
./build/BacklandsTests.exe --gtest_filter=MazeTest.ToroidalWrapping
```

Headless run — scripted input, hidden window, no frame pacing; writes screenshots and telemetry per checkpoint (see "Headless harness" below):

```bash
cd build && ./Backlands.exe --headless ../scenarios/pickup.txt
```

Artifacts land in `artifacts/<scenario>/<checkpoint>/` (gitignored). `--out <dir>` overrides, `--ticks N` caps the run.

### Build gotchas

- **From Git Bash the executables need MinGW on `PATH`.** Both `.exe`s link `libstdc++-6.dll` and `libgcc_s_seh-1.dll` dynamically. PowerShell finds them; Git Bash does not, and the process dies with exit code 127 and no output. Prefix with `PATH="/c/ProgramData/mingw64/mingw64/bin:$PATH"` or run from PowerShell. The same applies to **building** the test target from Git Bash: `gtest_discover_tests` runs the freshly linked exe to list tests, and without MinGW on `PATH` that step fails and make deletes `BacklandsTests.exe`.
- **Generator corruption (the most common breakage).** `CMakePresets.json` pins the generator, but a bare `cmake -S . -B build` (or any tool that ignores presets) still bypasses it. When such a reconfigure runs with the VS-bundled cmake, it rewrites the top-level `build/CMakeCache.txt` to `Visual Studio <N>` while every FetchContent sub-build under `build/_deps/*-subbuild/` keeps its `MinGW Makefiles` cache. A generator is immutable once written to a cache, so the nested raylib configure aborts with *"Does not match the generator used previously"*, the whole configure dies before emitting any `.vcxproj`, and the next build fails with `MSBUILD : error MSB1009: Project file does not exist. Switch: ALL_BUILD.vcxproj`. Recover by deleting **only** the top-level cache and re-running `cmake --preset mingw-debug`:
  ```bash
  rm -rf "build/CMakeCache.txt" "build/CMakeFiles"
  ```
  Leave `build/_deps/` in place — its sub-build caches are already MinGW and its downloaded sources (~150 MB of raylib/ImGui/rlImGui/googletest) are reused, so nothing re-downloads.
- **Game sources are listed once, in `BACKLANDS_GAME_SOURCES`**, and compiled once, into the static library `backlands_core`. `backlands_dev` (the debug panel) and `backlands_imgui` sit on top of it; `Backlands` and `BacklandsTests` only add an entry point. `backlands_core` does **not** link ImGui, so including ImGui from `states/`, `ui/` or `core/` is a compile error. Header-only additions need no edit.
- **Our code builds with `-Wall -Wextra -Werror`** (`backlands_options`; dependencies keep their own flags). `-DBACKLANDS_WERROR=OFF` turns the errors back into warnings.
- **Assets are copied at configure time** (`file(COPY assets DESTINATION ${CMAKE_CURRENT_BINARY_DIR})`), not at build time. After editing or adding anything in `assets/`, re-run the cmake configure step — a plain `cmake --build` will not refresh `build/assets/`.
- `target_compile_definitions(backlands_imgui ... IsTextureValid=IsTextureReady)` exists because rlImGui expects a Raylib API name newer than the pinned 5.0. Do not remove it while raylib stays at 5.0.
- ImGui and rlImGui are pinned to commits in `CMakeLists.txt`. Upgrading one is a deliberate edit there, followed by a look at the debug panel.

### CI

`.github/workflows/ci.yml` is started by hand, about once a phase (`gh workflow run CI`, or the Actions tab); pushing never starts it. On Linux it runs: the unit tests and all scenarios in a plain build and again under AddressSanitizer + UBSan (MinGW ships neither runtime), plus a compile of the shipping configuration. `tools/run_scenarios.sh <build dir>` runs every scenario twice and fails if the two differ, which is how an unseeded roll gets caught.

## Architecture

### Source layout

```
src/
  core/       Application, main, and the things everything may depend on
              (asset_load, render_settings, grid, rng, debug_log, dev_panel).
              Only Application and main may include a gameplay header.
  dev/        Developer tooling - the ImGui panel, seed table, headless harness.
              Only main.cpp includes it; BACKLANDS_DEV_TOOLS=OFF drops it.
  ui/         UIManager - the shipping HUD, inventory and map overlays.
  render/     All presentation: the renderers, the DrawQueue and the shared
              view_bounds cull. Renderers own their textures; no game state.
  world/      World (the shared base), Maze, Underworld, ItemSpawner, the overworld
              (noise, terrain_field, island, overworld) and world/generators/.
  entities/   Player today; mobs land here.
  items/      ItemType, ItemDatabase, CraftingSystem - data, no drawing.
  states/     GameState and the concrete states.
```

Two rules keep this honest. **Dependencies point inward toward `core/` and
`items/`**: `ui/` and `render/` may include `world/` and `entities/`, never the
reverse - a renderer knowing about the UI is the bug this layout is shaped to
prevent. And **`render/` is grouped by role, not by subject**: `maze_renderer`
does not sit beside `maze.hpp`, because all four renderers (mobs included)
share `view_bounds.hpp` and change together when the draw pipeline changes.

### Ownership chain

`main.cpp` → `Application` (owns the Raylib window, the `Run`, the `UIManager`, and a `unique_ptr<GameState>`; its `run()` is the frame loop) → one of two concrete states: `MazeState` or `OverworldState`. A state owns only presentation (its camera, renderers and render texture) and borrows the rest. A run starts on the surface; `--world maze` starts below. States swap through `requestState`, and the new one is told where to put the player by an `Arrival` (`game_state.hpp`: the spawn, a tile, or through entrance i).

**`Run` (`src/states/run.hpp`) owns everything that outlives a state: the seed, the `Player` (bag included), the `Calendar`, the gameplay random streams and both worlds.** `run.underworld()` and `run.overworld()` build their world on first use and return the same one ever after, so switching state destroys a view, never a world. States hold references (`Player &m_player`, `Maze &m_maze`, `Overworld &m_world`). A state places the player with `Player::teleport` — never `m_player = Player(...)`, which would wipe the bag on every world change. Each state's `update` calls `m_run.advance()` once, so the day counter runs at one rate in both worlds; anything that must carry on whichever world the player is in belongs in `Run::advance`. Inside a gtest body write `::Run`: gtest's `Test::Run()` shadows the name.

**`Underworld` (`src/world/underworld.hpp`) is the maze plus what happens to it**: the generation pipeline and `shiftZones()`. It knows nothing of the player, the UI or drawing, so the maze can shift while the player is on the surface. `MazeState::shiftZones` wraps it and marks the cached maps dirty.

**Randomness: one stream per system (`src/core/rng.hpp`).** `m_run.streams.magicBook`, `.passOut`, `.radiationFlicker` and `.push` are the long-lived ones; each maze shift makes its own from (seed, shift number). A new system appends an id to `rng::Stream` (never renumber) and gets its own stream. Never call raylib's `GetRandomValue`: it is one global stream seeded from the clock.

**`Calendar` (`src/world/calendar.hpp`) is one integer, ticks since the run began.** Everything else is derived from it: `day()` (the score), `timeOfDay()`, `yearDay()` (continuous, 0–80, offset to start mid-spring, plus `driftTicks`) and `season()`. A day is 15 real minutes (54 000 ticks), a season 20 days. Never store a second clock beside it.

`main.cpp` decides everything that must be known before the window exists and hands it over as one `AppConfig` (seed, headless, window size, blit scale, and three non-owning pointers: an `InputSource`, a `CaptureSink` and a `DevPanel`, all null in the shipping game). `Application` borrows those; `main` keeps them alive longer than the `Application`.

The window reopens at the size and place it was closed at, maximised or fullscreen included (`core/window_state.hpp`, `window.ini` in the working directory; headless ignores it). Fullscreen is a borderless window at the monitor's own resolution: toggle it with `toggleFullscreen()` from that header, never raylib's `ToggleFullscreen`, which changes the monitor's mode.

`GameState` (`src/states/game_state.hpp`) is the extension point for future states (main menu, death screen). `Application` has no game logic — everything gameplay-side belongs in a state.

### World: the seam between the two worlds

`World` (`src/world/world.hpp`) is the base both `Maze` and `Overworld` derive from. It holds the shared toroidal geometry as plain data (`getWidth`, `wrapX`, `toGridX`… non-virtual, so generator inner loops stay fast) and a narrow virtual contract: `isSolid`, `getItem`/`setItem`/`getItemState`, `findNearestEmptyItemCell`. `Player`, `UIManager`, `ItemRenderer` and `ViewBounds` take `World&`. Anything only one world has is **not** on the interface: maze-only rules (room/corridor seal via `Maze::isSealedFrom`, doors, cupboards, the magic book) run behind `if (Maze *maze = world.asMaze())`, and surface-only data behind `asOverworld()`. Add to the virtual contract only what *both* worlds genuinely answer.

### Entrances: the way between the worlds

- **`world/entrances.*`** places 4–6 `Entrance`s on the island as a pure function of the seed (one of each type, extras are hatches; a hatch replaces the sinkhole if no wetland is far enough out; the lift is on a mountain near the middle of the map, and the nearest to it) and maps each to a maze cell by scaling the eligible land onto the maze (`mazeCellUnder`), so west stays west. The `Overworld` owns the list, including what the player has done to it (`discovered`, `opened`) and what the season is doing to it (`shut`: `SNOW` / `FLOOD`, set every tick by `Overworld::setDate`, which also takes the stick out of a shut hatch). Each entrance keeps the ground it stands on (`temperature`, `ground`, `byWater`) so that costs no terrain lookups.
- **`Underworld`** takes those cells as `LandingWish`es and snaps each to the nearest unradiated room no shifting strip can touch. Landing i belongs to entrance i. Landings are added after generation and roll nothing, so a seed's maze is the same without them. `Run::underworld()` therefore builds the overworld first. Widening the strips must keep these rooms clear.
- **`states/entrance_rules.hpp`** decides what trying one does and takes the payment, `tryFromAbove` and `tryFromBelow` (a hatch or vent never opened from above must be pushed, rolled on `streams.push`; a failure jams it for that `Calendar::seasonCount()`); **`states/travel.hpp`** is the walk through as keyframes of one time value (position, pose, lift doors, black). A state gives the player no input while its `Travel` is active. Leaving ends black, then the state switches, and arriving starts black.
- **`Run`** holds the gates: `kUnlockDay` (10), `stirDay` (unlocked and one discovered, whichever is later) and `entryDay`. Using an entrance counts as discovering it.
- **`weather`** (`world/weather.hpp`) — extreme weather (one event a season) and drought, as pure functions of (seed, season); nothing is stored. `celsiusShift` is what it adds to `Overworld::celsiusAt`; it never moves the snow line. `render/weather_renderer.*` draws it in window space after the blit, masked per tile so a blizzard stays on snow and a heatwave off it. `Overworld::dryBedAt` is a lake tile a drought has dried (`TileSample::shallow` against `droughtLevel`, which ramps over a day); `biomeAt` still says `LAKE`.
- **A drought entrance** is appended by `Run::advance`, with its landing, and stays for good: `lakeBed` and `underwater()` whenever there is no drought. So entrance and landing lists can grow mid-run; keep indices, not references.
- **`Run::advance(ticks, below)`** also runs the 3× season drift (paused during extreme weather, so an event lasts its real minutes) and the snapping stick (`wentDown` / `cameUp`).
- **`Landmark`s** (`world/landmarks.*`) — one 15–30 tiles from half of the entrances and as many standing alone; `kSmallShare` (15 %) are camps and shacks, never on mountain, as lists of `Piece`s that block and sort on their own. `LandmarkRenderer` draws `assets/landmarks.png`, built by `tools/build_landmarks_sheet.py`, whose `FRAMES` must match its `kFrames`.
- **Crafted maps** mark the landings of entrances discovered by then (`MazeState::knownEntrances`, drawn once by `UIManager::markMapDrawn`).
- **`EntranceRenderer`** draws both ends. Hatch and sinkhole lie flat under the queue; a lift is queued twice, cabin and doors, so a passenger sorts between them. `assets/entrances.png` is built by `tools/build_entrances_sheet.py`, whose `FRAMES` must match `render/entrance_sprites.hpp`.
- **`Vitals`** (`entities/vitals.hpp`, in `Player`) is health and stamina with every cost and rate as a constant. **Loose sticks** are not stored: a hash of the forest tile says one is there, and `Overworld` records only the day one was taken. They read as items through `getItem` but are not solid.
- Events that mean the same in both worlds are shown by `showPlayerEvents` (`states/state_common`); each state must still drain the rest, or they go off after the next switch.

### Maze: one flat array, toroidal, with parallel layers

`Maze` (`src/world/maze.hpp`) is an implicit grid graph in a 1D `std::vector<int>`; neighbours are implied by geometry, never stored.

**`getIndex(x, y)` wraps toroidally** — `(x % w + w) % w`. There is no bounds checking anywhere, and out-of-range coordinates silently wrap to the far edge rather than returning a wall. Code that walks off the grid produces wrong-but-valid results, not crashes. Keep this in mind for any neighbour scan near an edge.

Several vectors are indexed identically and must stay the same length: `m_grid` (cell type), `m_visible`, `m_lightLevel`, `m_radiationMap`, `m_items`. Sparser per-cell data uses `std::map<int, T>` keyed by the same 1D index (`m_itemStates`, `m_cupboardInventories`).

`m_items` is the **single source of truth for placed items** — there are no per-item-type lists. `setCell` maintains `m_nonWallCount` / `m_corridorCount` incrementally, so the stat getters are O(1); write cells through `setCell`, not by touching `m_grid`.

Cell types are `CELL_WALL` / `CELL_CORRIDOR` / `CELL_ROOM`, and the corridor/room split drives real behaviour: `AreaState::ROOM` means fully lit (BFS flood), `AreaState::CORRIDOR` means the renderer draws everything and hides it with a screen-space light mask instead of an FOV check. The player switches between them through explicit door transitions (`K`/`L`), not by walking.

### Generation pipeline

Run in this order in `Underworld::generate()`, all sharing one `std::mt19937` seeded with the run's seed, so a seed fully determines the world (and the named seeds in `dev/debug_seeds.hpp` stay valid):

1. `BSPGenerator` — recursive space partition, carves rooms, merges adjacent ones, returns a middle-room index used as both the Prim's start and the player spawn.
2. `PrimsGenerator` — grows the corridor web through the space between rooms.
3. `LoopGenerator` — smashes walls to break the perfect maze into loops.
4. `TunnelBorer` — BFS-based connectivity guarantee; bores tunnels to any room Prim's missed.
5. `PrimsGenerator::pruneSmallAlcoves`.
6. `ItemSpawner::spawnInitialItems`.

Each generator exposes both `generate()` (whole maze) and `generateZone(startX, startY, w, h)` (a rectangle). The zone variants exist for the "Tic-Tac-Toe" shifting-zone regeneration in `Underworld::shiftZones()`, which clears eight strips of the maze, re-runs the pipeline inside them, and asks the `ItemSpawner` to replenish exactly what `Maze::clearItemsInZone` reported destroyed. The strips are derived from the maze's dimensions by `Underworld::buildTicTacToeZones`.

Doorway punching is shared in `GeneratorUtils::punchDoorways` and enforces one door per room (`Maze::isValidDoorPlacement`).

### Rendering

Data and presentation are strictly separated: `MazeRenderer` (terrain), `PlayerRenderer` (sprite + animation timer), `ItemRenderer` (world items *and* inventory icons). Renderers own their textures; `loadTextures()` is called from `MazeState::onEnter`.

`MazeState::render()` has a fixed, order-sensitive pipeline:

1. `buildLightMask(...)` **before** `BeginTextureMode` — it uses its own render texture.
2. Scene into `m_screenTarget`: maze terrain, then the **Y-sorted `DrawQueue`** (`src/render/draw_queue.hpp`): the player and every visible item are pushed with their base Y (the world-pixel row their feet touch) and drawn back to front by a stable counting sort. The player is pushed first so an exact tie goes to the furniture, as under the old fixed layers. `scenarios/ysort.txt` exercises the cases; on every other maze scenario the output is byte-identical to the layered version. A renderer that draws into the queue implements `Drawer`: it binds its subject in `collect()` and draws one entry in `drawQueued(a, b)`.
3. `drawLightMask()` (corridors only), then the radiation darkness rectangle, still inside the render texture.
4. `EndTextureMode`, then blit `m_screenTarget` to the screen, wrapped in `m_tripShader` when `Player::getMushroomEffectStrength() > 0`.
5. The magic-book overlay and all `UIManager` output draw *after* `EndShaderMode` — they are intentionally exempt from the trip distortion. `DebugOverlay::render` goes last of all, because ImGui must own the final draw of the frame.

**Two pixel spaces — canvas and window.** The scene renders into `m_screenTarget` (the *canvas*) at `camera.zoom = 1.0`, so a 32px cell is exactly 32 texels, and the canvas is then blitted to the window at `RenderSettings::blitScale`. The invariant is an integer **art** pixel, not an integer blit: all art is 16px drawn at 2× onto the canvas, so an art pixel covers `2 × blitScale` window pixels and that product must be whole — hence the allowed set {1, 1.5, 2, 3} (art at 2×/3×/4×/6×; default 1.5, ~27 tiles across a 1280 window) and why the old 1.2 shimmered. Canvas size is `ceil(window / blitScale)` (`Viewport::canvasFor` in `src/core/viewport.hpp`) — a bigger window is a bigger canvas showing more tiles; sprites never resize. Every render call takes a `Viewport` alongside the camera instead of calling `GetScreenWidth()`: the scene passes, `ViewBounds`, and the light mask all work in **canvas** space; `UIManager`, the pass-out fade and the magic-book overlay (drawn after the blit, through a `windowCamera` with `zoom = blitScale`) work in **window** space. Mouse input arrives in window pixels — convert through `MazeState::windowToCanvas` before `GetScreenToWorld2D`. `GetScreenWidth()` is only ever the window; if you find yourself calling it inside the render texture, you are in the wrong space.

`m_screenTarget` and `MazeRenderer::m_lightMask` are reallocated whenever the canvas size changes; anything else caching canvas-sized textures needs the same check.

**One pixel density: `src/core/grid.hpp`.** Every sheet in `assets/` is 16 art px per cell (`SOURCE_TILE`) drawn at 2× (`WORLD_SCALE`), so a cell is `CELL = 32` canvas px. Draw sites address sheets in whole tiles with `grid::srcTile(col, row, w, h)` and derive the destination from the source with `grid::destFor` / `grid::standingOn` — a destination rectangle never carries a scale of its own, and a hand-measured off-grid source rectangle is a bug. Tall furniture stands on its floor cell and grows upward (`standingOn`); a 2-cell table is rooted on its right-hand tile. `Maze::getCellSize()` still exists for world-to-grid maths, but renderers use `grid::CELL`.

The workshop furniture sheet is the one asset that was not authored at this density: the pack draws a locker on 2×4 tiles where the game places it on 1×2 cells. `assets/PostApoc_Workshop_16px.png` is the pack sheet halved by `tools/downsample_sheet.py` (box-average, snap to the sheet's own colours, and a three-way alpha vote that keeps the drop shadows partial — flattening them turns table undersides into slabs). Regenerate it from `../Asset packs/PostApoc_Workshop/PostApoc_Workshop_WithShadow.png` rather than editing it by hand; a 32-based pack (`Mobs/`) goes through the same tool before it enters `assets/`. Once halved, that sheet is an 8px atlas, so some of its rectangles are written in art pixels rather than tiles. `PostApoc_Workshop_Icons.png` is already 16px inventory icons and is used as-is.

**Every sheet in `assets/` is quantized to the master palette** (`assets/palette.json`, 77 colours in 7 ramps, one palette for both worlds; reasoning and maintenance rules in `docs/palette.md`). `python tools/quantize.py <src> assets/<name>.png` is how a sheet enters `assets/` (the overworld sheets `ow_water/swamp_water/ice/glints/steps/river/coast/terrain/shades/fades/props/props_wet.png` and the generated `src/render/overworld_sprites.hpp` are built instead by `tools/build_overworld_sheets.py`, which records every crop and edit), and `python tools/quantize.py --check assets/` must report 100 % — a stray colour is a defect. Sources stay outside `assets/` so a palette change re-quantizes from the original. C++ never spells a colour: `src/core/palette.hpp` is the palette as `constexpr Color` ramps, **generated** by `tools/palette_header.py` from the JSON along with `palette_strip.png` and `palette_swatch.png` (re-run after any palette edit; `palette.json` is edited by hand; `PaletteHeader.MatchesStrip` fails if header and strip drift), and `src/render/theme.hpp` maps hand-chosen roles (`theme::ink`, `theme::bad`, `theme::radiationGlow`…) onto ramp steps. UI and renderers name a role; only `DrawTexture` tints stay `WHITE`.

Two more derived assets: `mushrooms_pixel_asset.png` is no longer the pack sheet but a PixelLab img2img pass over a 0.7× shrink of it, forced to the pack's palette and then hand-trimmed to 3 columns (six variants per kind; the renderer's hash is `% 6`), so mushrooms stay small on the 2× grid; `workshop_prop_icons.png` holds the paper and pencil inventory icons cut at native 1:1 from the pack's furniture sheet — UI icons are stretched into a slot in window space, so they sit outside the world-density rule. Two deliberate exceptions to "everything at 2×": those two icons, and the magic book, drawn at 1.5× because at a full cell it swallowed its table.

The corridor light mask is not on the grid: its gradient is a 512px stamp (`MazeRenderer::kLightGradientDiameter`) scaled to `3 * CELL * lightSizeScale`, and its three tunables have exactly one home, `RenderSettings` — `MazeRenderer` seeds from it. A dark `scene.png` in a corridor is usually the radiation flicker peaking on that tick, not the mask.

### Items, crafting, spawning

`ItemType` (`src/items/item.hpp`) is one unified enum for both grid interactables and inventory items. Behaviour is data, not switch statements: `ItemDatabase` is a static registry of `ItemDefinition` (`isPlaceable` / `isPickable` / `isConsumable`, stack size, UI sprite rect) — query `ItemDatabase::getDef(type)` rather than special-casing an enum value. `CraftingSystem` is the equivalent static registry of `Recipe`.

Both need `ItemDatabase::init()` and `CraftingSystem::init()` before use; these are called in the `Application` constructor, so any test or tool that does not build an `Application` must call them itself.

`ItemSpawner` owns *all* placement rules (barrels avoid doorways, mushrooms grow in clumps in radiated room corners, cupboards hug walls, tables need two adjacent room tiles). Adding an item type means adding a spawn method there — `Maze` and the renderers only need to recognise the new enum value.

### Player ↔ UI communication

`Player` never touches the UI. It sets one-shot boolean flags which `MazeState` drains each frame via the `pollEventX()` methods (`pollEventMushroomConsumed`, `pollEventMapCrafted`, …) — each poll returns the flag and clears it — and translates them into `UIManager::showPopup(text, PopupType, duration)` calls.

`UIManager` is a state holder and mailbox, not a caller: it owns inventory/cupboard/map-overlay open state and the popup queue.

Its one write path into the game is `handleInventoryInput(Player&, World&)` (plus `handleSlotNavigation(in)` for the keyboard), called from `MazeState::handleInput` — the input phase, before any drawing. `UIManager::render` and `renderInventory` are read-only with respect to the `Player` and the `Maze`; they only write hover bookkeeping for the tooltip. Both passes take their geometry from `InventoryLayout::compute`, so a click is hit-tested against exactly the rectangle that gets drawn. Keep that direction: new UI widgets resolve their clicks in `handleInventoryInput` and add their rectangle to `InventoryLayout`, never mid-draw.

`DebugOverlay` (`src/dev/debug_overlay.hpp`) is the development panel, split out of `UIManager`. The game sees only its base class `DevPanel` (`src/core/dev_panel.hpp`), which holds the request flags and, used by itself, is a panel that does nothing - the shipping game's (null object pattern). `main` attaches a `DebugOverlay` for `--dev`; it owns ImGui from `onWindowReady` to `onWindowClosing`, so without `--dev` ImGui is never initialised. It is a *view*: presentation values the game needs regardless (torch on/off, camera zoom, the three light-cone numbers, show-zones) live in `RenderSettings`, which `MazeState` owns and the overlay edits by reference; only debug-only state (the god-view minimap texture, magic-book and trip forcing, status strings) belongs to the overlay. It uses the same mailbox convention — `MazeState` reads and clears `triggerTicTacToeRegen`, `triggerMagicBookSpawn`, `triggerForceTrip`, `triggerEndTrip`. Debug buttons must call the same public entry points the real systems will use, so they keep exercising the shipping path.

The panel is a fixed strip (date, weather, world switch, refill) over folding sections, the same ones in the same order in both worlds. Open one with `section(name)`; which are open is remembered by name in `debug_panel.ini`, in the working directory (`dev/panel_state.hpp`). Both states apply its clock controls through `runDevClock`.

`Backlands.exe --dev` arms the panel (`src/dev/dev_mode.hpp`) and `F1` shows/hides it. `--headless <scenario> --dev` draws it into `frame.png`, but a scenario cannot click it. The `mingw-ship` preset leaves it out of the binary.

### Headless harness

`Backlands.exe --headless <scenario>` replaces the keyboard with a text file and the screen with a directory. The game side is two small things in `core/capture.hpp`, and everything else lives in `dev/`:

- **`Telemetry`** is a POD a state fills on request — `GameState::snapshot(Telemetry&)`, the mirror image of `InputState`: a value out, no JSON and no file I/O in `states/`. `MazeState::snapshot` reports player cell/facing/area, the camera's world rect, the bag, the items the canvas would draw (same `isCellRenderable` rule as `ItemRenderer`), and the maze counts.
- **`CaptureSink`** is four hooks per tick. `Application::run` brackets the tick with `beginTick` / `endTick(tick, telemetry)`; `MazeState::render` calls `onSceneReady(m_screenTarget)` **immediately after `EndTextureMode`** and `onFrameReady()` **immediately before `EndDrawing`**. Those two positions are the whole point: the canvas is complete only there, and the back buffer is undefined after the swap — so the frame capture cannot be done from `Application`.

The `dev/` side: `scenario.hpp` (grammar + parser, documented in its banner), `scripted_input.hpp` (compiles the command list into one `InputState` per tick up front, mirroring `pollHardwareInput`'s held/pressed semantics exactly), `headless_mode.hpp` (CLI), `json_writer.hpp` (emit only — the project deliberately has no JSON parser), and `headless_harness.hpp` (the `CaptureSink` that writes `scene.png`, `frame.png`, `telemetry.json` per checkpoint and `run.json` per run). A `checkpoint` is an idle tick: it records the world after every command before it has settled for one tick, with nothing from the next command leaked in.

Headless still needs a GL context (render texture, trip shader), so the window is created with `FLAG_WINDOW_HIDDEN` rather than not at all; `SetTargetFPS` is skipped and no `DevPanel` is attached. Two things the harness depends on that are easy to break: **every roll coming from a seeded stream** (`core/rng.hpp`, never `GetRandomValue`), and **`rlDrawRenderBatchActive()` before `LoadImageFromScreen`** (rlgl only flushes its batch at `EndDrawing`, so without it the UI drawn last is missing from `frame.png`). The contract is that one scenario run twice produces byte-identical artifacts; `diff -r` two `--out` directories to check.

Scenarios live in `scenarios/` at the repo root — they are not assets and do not go through the configure-time copy. Named seed fixtures for them are in `dev/debug_seeds.hpp` (`mushroom_room` = seed 3 has a mushroom in pickup range at spawn; `furniture_room` = seed 1 and `barrel_room` = seed 38 put tables, cupboards and a toxic barrel in view for presentation checks — `scenarios/furniture.txt` and `barrel.txt` are single-checkpoint scenarios that exist for their `scene.png`). `ysort.txt` walks the player in front of and behind furniture. `overworld_walk.txt`, `overworld_wrap.txt`, `overworld_coast.txt` and `overworld_coastal.txt` use the `world overworld` header line; the last three also use `spawn X Y` (a dev-only start tile) to begin three tiles short of the seam / on a plain sand spit / in coastal scrub behind a dune beach. `overworld_seasons.txt` has no `day` line on purpose: run it with `--day N` to see the spawn's snow edge and the woods east of it in any season. `overworld_snowline.txt` starts on seed 1's mountain snow edge on Day 0; `overworld_ice.txt` on a lake half frozen on Day 52. `entrance_hatch.txt`, `entrance_vent.txt` and `entrance_lift.txt` are round trips on seed 1, `entrance_sinkhole.txt` is the one-way fall, `entrance_locked.txt` is before Day 10, `entrance_push.txt` and `entrance_vent_below.txt` try to leave by ones never opened from above, `sticks.txt` picks up a loose stick, `entrance_snow.txt`, `entrance_flood.txt` and `entrance_drought.txt` show what the seasons do, and `map_marks.txt` crafts a map beside a ladder; `weather_*.txt` and `landmark_*.txt` are single screenshots; they use `give ITEM [N]` to start with items in the bag. A scenario with no `world` line starts in the maze.

Cached render textures (`DebugOverlay::m_mapTexture`, `UIManager::m_magicBookMapTexture`, per-instance drawn maps) are regenerated only when marked dirty. Any code that changes maze layout must call **both** `DebugOverlay::markMapDirty()` and `UIManager::markMagicBookMapDirty()`.

### Overworld: island generation

The surface is a 4000×4000-tile world that wraps like the maze, with a ~2.7k-tile island centred in it and ≥500 tiles of open ocean to the seam, so no generator has to be seamless across the wrap (`IslandTest.TheWrapSeamLiesInOpenOcean` guards this). Three layers:

- **`TerrainField`** (`world/terrain_field.hpp`) — height, base temperature (t0) and moisture as **pure functions** of (x, y, seed), built on our own noise (`world/noise.hpp`: hash → gradient noise → fBm / ridged / domain warp). Height is the land score: warped-radial falloff + hills + ridged mountains, with a hard cliff past 0.92 radii. Never stored per tile. `IslandConfig` holds the compile-time shape; generation constants are not live settings.
- **`IslandMap`** (`world/generators/island_generator.*`) — whole-island passes on a coarse grid (1 cell = 8×8 tiles): ocean flood, priority-flood depression filling, lakes, D8 drainage, flow accumulation, rivers (cells with enough upstream area, so every river ends in a lake or the ocean by construction; a lake's outlet cell gets a reach from its centre too, so the river leaving a lake starts in its water), swamps (~1 in 3 warm lakes in a band 15-25 % of the way inland, then every lake in that band whose banks would be wetland - so swamps form regions and no open lake sits in a marsh - plus the river cells near them along the flow), coastal scrub (shore cells scored by shelter - 0.5 minus the ocean share around them, so the back of a bay scores high - with outlying islands scored as the mainland's 90th-percentile bay, plus broad noise; the top 15 % are chosen, which the zone's sideways spread turns into ~30 % of the coastline), and Euclidean distance fields to water, ocean, swamp water and the chosen coastal shore. `Island` (`world/island.*`) combines both: `sample(x, y)` classifies any tile in O(1) (ocean → lake/swamp → river/swamp → marsh → `biome::classifyLand`, a Whittaker lookup in `world/biome.hpp` → grassland or forest within `kCoastalReach` of a chosen shore becomes `COASTAL`) and picks the spawn. **There is no snow biome**: land colder than `kAlpineTemperature` is `MOUNTAIN` with shade 1 (alpine), and snow is seasonal cover (below). Coarse data reaches tiles only through smooth fields - bilinear distances, never a yes/no per coarse cell, which cuts land into 8-tile squares (the beach once did). It also gives each tile a `shade` step (grassland open/meadow edge, forest edge/deep, mountain plain/alpine, coastal grass/sand patch, beach plain/dune - a dune beach backs coastal scrub, and only it grows palms) that the renderer fades by and prop density follows, and river tiles a `flow` byte (`flowStep`: one of 8 downstream directions, from the nearest reach) that the renderer scrolls the water by.
- **`Overworld`** (`world/overworld.*`) — the `World` implementation. Tiles live in 32×32 **chunks** generated on demand and dropped by `retainAround` (memory scales with the view, not the world). A chunk is sampled with a `shoreline::kPasses`-tile apron and run through `shoreline::tidy` (`world/shoreline.hpp`), which floods one-tile nubs, one-wide strips and corner-only water joins - shapes the corner tiles draw as a cut channel - and is exact inside the apron, so chunks agree at their borders. `Island::sample` is the untidied classification. Props come from per-chunk Bridson Poisson-disc points (`world/generators/poisson.*`), thinned by a biome density roll; a chunk yields any point within `kPropSpacing` of a higher-priority (lower-index) neighbour's point, so spacing holds across borders whatever the build order. Each chunk's Poisson points are memoised by chunk key apart from the chunks (`points`; sampling is ~70 % of a build and every set is read by up to five builds), and `OverworldState` calls `prefetchAround` each tick to build one missing chunk within `kPrefetchChunks` (2, inside `kRetainChunks` = 3) - so walking builds at most one chunk per tick instead of two or three on the tick a border is crossed. Player changes (a removed prop) live in a sparse **change record** outside the chunks and are re-applied on every rebuild. Water is walkable for now (no swimming/boat until Phase 9).
- **`Climate`** (`world/climate.hpp`, owned by `Overworld`) — the seasons. A chunk stores each tile's t0 and a `drift` bit and **never reads the date**, so props and ground are the same whatever day a chunk is built. `Climate` slides one number, the snow line, through the year: `celsius = 25·(t0 − snowLine(yearDay))` plus a ±4 °C daily swing, and snow lies where `takesSnow(biome)` (grass, forest, mountain — never wetland, beach or coastal) and t0 is under the line. Water under the line freezes where `canFreeze` allows: lakes anywhere, rivers only where `biome::mountainous`, never swamp or sea. The line's knots are quantiles of the island's own t0 sample (70 % of mountains at year days 0/60, the alpine peaks at 16/44, none in summer, the coldest 32 % of land at midwinter), joined by a periodic PCHIP curve. `Overworld::celsiusAt` / `snowAt` / `frozenAt` take a `Calendar`.

`OverworldRenderer` takes the `Calendar` in `renderTerrain` and `collect`. Snow is the snow/drift fade layers driven by `snowAt` rather than by a biome; ice is a water fade (shader layer 6, `assets/ow_ice.png`, weight in the info texture's alpha) drawn after swamp water and before the banks. A prop's hash picks a **species** (a per-biome pool) once, and the date picks its **`Look`** (in leaf, turning, autumn, bare, snowed) through a per-tree leaf calendar hashed from its tile (`leafLook`); `spriteFor(type, biome, shade, variant, look)` is the pure lookup. Ground decals take the date too (`decalFor`: spring bloom, autumn wilt, snow decals). Bushes are deciduous species too (bare shrubs in winter); coastal scrub's trees and bushes are `fixed` and stay in leaf all year. Evergreens change only under snow: each PC2 pine and fir has an `_SNOW` twin that `build_overworld_sheets.py` paints with `snow_laden` (same crop, outline untouched). `OverworldRenderer` autotiles the ground on a **dual grid** (each tile sits on a cell corner and picks one of 16 shapes from the 4 cells meeting there, `cornerMask`), blends biomes without tiles through a dithered fade shader (`assets/ow_fade.fs`, weights rebuilt per frame by `buildFades`), samples water by world position so it flows and sways, and sends props through the shared `DrawQueue`. `StepEffects` (`render/step_effects.hpp`) leaves footprints in a fixed 256-slot ring buffer - presentation only, not world data. Two rules that bite when touching the renderer: a tiled layer must also cover the cells of any layer that sits on it, or a rim of the layer below shows; and fade weights only ever nest (snow ≤ gravel, drift ≤ snow). The debug panel's overworld view (`DebugOverlay::render(Player&, Overworld&, const Calendar&, …)`) shows the time (in both worlds: a year slider that scrubs the clock live from day 1 of summer to the end of spring, and four buttons that jump to each season's peak, both through `triggerSetYearDay` → `Calendar::setYearDay`; buttons that skip to the next extreme weather, drought or flood; and a clock-speed multiplier, `timeScale()`), °C and snow at the player, the share of land under snow, island stats and a biome+snow / height / °C map, and raises `triggerNewIsland` / `triggerRemoveProp`, which `OverworldState` drains. In both worlds a click on the debug map raises `triggerTeleport`; the state moves the player there, snapped to the nearest open tile (`World::nearestOpenCell`).

### Input

Input is a value, not a global. `pollHardwareInput()` in `src/core/input_state.hpp` is the **only** place raylib's keyboard/mouse API is called (plus the `F1` dev-panel toggle in `Application::run`, deliberately kept outside the struct). It fills an `InputState` POD — named actions (`pickup`, `door1`, `moveUp`…) split into held and pressed, plus mouse position and buttons — which `Application::run` obtains from an `InputSource` each tick and passes to both `GameState::update(dt, in)` and `render(in)`. Gameplay reads `in.pickup`, never `KEY_P`; a rebinding is one line in `pollHardwareInput`, and a test drives `Player::update` by filling the struct by hand. Movement and door/pickup handling live in `Player::update`; everything else is in `MazeState::handleInput`.

Time is fixed, not measured: every tick advances the simulation by `Application::kFixedDt` (1/60 s). `SetTargetFPS(60)` paces the loop to real time; nothing reads `GetFrameTime()` or `GetTime()`. `Application::run(RunConfig)` takes `maxTicks` so a harness can bound a run. A click that lands on the debug panel (`ImGui::GetIO().WantCaptureMouse`) is stripped from the `InputState` before the game sees it.

WASD/arrows move · `K`/`L` door 1 / door 2 · `P` pick up · `I` inventory · `O` interact (cupboard, entrance, ladder) · `U` use/consume (or close fullscreen map) · `Q` enter placement mode, then left-click a visible floor tile · `1`–`5` hotbar · `F11` fullscreen · `F1` debug panel (only with `--dev`).

Command line: `--seed <name|number>` pins the world (`src/dev/debug_seeds.hpp`), `--dev` arms the debug panel, `--world maze` starts below instead of on the surface, `--day N` starts the clock on run day N (`src/dev/dev_mode.hpp`; 0 mid-spring, 10 entrances unlock, 20 midsummer, 42 peak autumn, 60 midwinter), `--headless <scenario> [--out <dir>] [--ticks N]` runs a scripted scenario with no window (`src/dev/headless_mode.hpp`; a `seed` line in the scenario overrides `--seed`, a `day N [hour]` line overrides `--day`).

## Tests

Nine files, split by subject:

- `tests/test_maze.cpp` — maze indexing, toroidal wrapping, generator invariants (rooms carved, connectivity, no diagonal leaks), the derived Tic-Tac-Toe zone layout, `isCellRenderable`, and the `grid.hpp` geometry.
- `tests/test_inventory.cpp` — pickup/drop/stack/swap rules and crafting, including the full-bag edge cases.
- `tests/test_magic_book.cpp` — book spawn candidate selection and its search radius.
- `tests/test_harness.cpp` — the scenario grammar, the tick timeline it compiles to (held vs pressed, checkpoints as idle ticks, mouse persistence), the JSON emitter's exact output, the `--headless` CLI, and both states' `snapshot` against a generated world.
- `tests/test_overworld.cpp` — noise, Poisson spacing, island determinism, spawn rules, river termination, lone lakes, the open-ocean seam, coastal scrub's share of the coast and its reach, palms only on dune beaches, cross-border prop spacing and build-order independence, the change record surviving eviction, prefetch order and budget, wrap continuity, the player colliding with a tree, step effects (which ground takes which mark, mark lifetimes, the ring keeping the newest, no print when stood still, a footfall per walk frame), and the renderer's pure parts (corner masks, every prop kind having a sprite in every land biome and look, autumn colour only ever a look, atlas frames not overlapping). The suites share one generated island (`sharedWorld()`) because generation costs ~0.2 s in Debug.
- `tests/test_seasons.cpp` — the calendar (start date, day length, Day 20 in mid-summer, wrap, drift), the climate (0 °C on the snow line, the seasonal snow targets, PCHIP monotone between knots, midwinter covering the island's heart and sparing wetland, plausible °C, the daily swing, which water freezes and when), the deciduous leaf year in order, every evergreen having a same-sized snow frame, and spring bloom. Its own shared island, `seasonWorld()`.
- `tests/test_run.cpp` — the `Run`: maze and surface changes surviving a state switch, a shift with no `MazeState` alive, a shift ignoring other systems' rolls, reseeding, and the random streams.
- `tests/test_entrances.cpp` — placement rules over seven seeds, landings keeping the entrances' order and surviving shifts, the screwdrivers, opening rules and costs, `stirDay`, vitals, sticks growing back, landmarks' distances and collisions, and every trip being black where its halves meet.
- `tests/test_weather.cpp` — extreme weather's timing and kinds, drought odds, snow and floods shutting entrances, the lake-bed entrance coming and going, 3× drift pausing in a storm, and the snapping stick.

The test target links the whole game including Raylib and ImGui, so tests can construct real game objects, but must not open a window. Anything needing `ItemDatabase` or `CraftingSystem` must call their `init()` itself — only the `Application` constructor does that in the shipping path.

## Conventions

- Members are `m_camelCase`; classes are `PascalCase`; files are `snake_case.cpp/.hpp`.
- Includes are project-root relative (`#include "world/maze.hpp"`) — `src` is on the include path.
- Headers carry banner comments (`// ==== ClassName ====`) explaining the algorithm and its complexity. This is a portfolio project; new systems are expected to document the CS concept behind them the same way.
