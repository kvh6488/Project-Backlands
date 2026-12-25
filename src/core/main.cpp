#include "core/application.hpp"
#include "core/debug_log.hpp"

// Everything under dev/, and every command line flag with it, is absent from
// a build configured with BACKLANDS_DEV_TOOLS=OFF.
#ifdef BACKLANDS_DEV_TOOLS
#include "dev/debug_overlay.hpp"
#include "dev/debug_seeds.hpp"
#include "dev/dev_mode.hpp"
#include "dev/headless_harness.hpp"
#include "dev/headless_mode.hpp"
#include "dev/scenario.hpp"
#include "dev/scripted_input.hpp"

int main(int argc, char **argv) {
  // Before anything that can log — seed resolution warns about a bad --seed.
  debuglog::enableAnsiColors();

  AppConfig cfg;
  // A seed fully determines the world, so resolving it here (rather than
  // hardcoding one in MazeState) turns "reproduce that bug" into a command
  // line flag instead of a recompile. See dev/debug_seeds.hpp.
  cfg.seed = debugseeds::resolveFromArgs(argc, argv, &cfg.seedNote);
  // Without --dev the debug overlay is unreachable, so the game plays exactly
  // as a player would meet it. See dev/dev_mode.hpp.
  const bool devMode = devmode::enabledFromArgs(argc, argv);
  const std::string world = devmode::worldFromArgs(argc, argv);
  if (world == "maze") {
    cfg.startWorld = StartWorld::MAZE;
  }
  cfg.startDay = devmode::startDayFromArgs(argc, argv);

  headless::Options hl = headless::parseArgs(argc, argv);
  if (!hl.error.empty()) {
    debuglog::log("HEADLESS", "%s", hl.error.c_str());
    return 2;
  }
  if (!hl.enabled) {
    DebugOverlay panel; // outlives the Application, which only borrows it
    if (devMode) {
      cfg.devPanel = &panel;
    }
    Application app(cfg);
    app.run();
    return 0;
  }

  // --- Headless: scenario in, artifacts out. See dev/headless_mode.hpp ---
  scenario::Scenario sc;
  std::string error;
  if (!scenario::parseFile(hl.scenarioPath, sc, error)) {
    debuglog::log("HEADLESS", "%s: %s", hl.scenarioPath, error.c_str());
    return 2;
  }
  if (sc.seed != 0) {
    cfg.seed = sc.seed;
    cfg.seedNote = "pinned by the scenario";
  }
  if (sc.world == "OVERWORLD") {
    cfg.startWorld = StartWorld::OVERWORLD;
  } else if (sc.world == "MAZE" || world.empty()) {
    cfg.startWorld = StartWorld::MAZE; // a scenario's default, unlike a run's
  }
  if (sc.hasDay) {
    cfg.startDay = sc.day;
    cfg.startHour = sc.hour;
  }
  if (sc.hasSpawn) {
    cfg.arrival = Arrival::tile(sc.spawnX, sc.spawnY);
  }
  cfg.give = sc.give;
  cfg.headless = true;
  cfg.windowW = sc.windowW;
  cfg.windowH = sc.windowH;
  cfg.blitScale = sc.blitScale;

  // With --dev the panel is drawn too, so its layout can be looked at in
  // frame.png. A scenario cannot click it: ImGui reads the real mouse.
  DebugOverlay panel;
  if (devMode) {
    cfg.devPanel = &panel;
  }

  // Both outlive the Application, which only borrows them.
  ScriptedInput input(sc);
  HeadlessHarness harness(input, hl.outDir, cfg.seed, hl.scenarioPath);
  cfg.input = &input;
  cfg.capture = &harness;

  debuglog::log("HEADLESS", "%s: %d ticks, %d checkpoints -> %s",
                hl.scenarioPath, input.tickCount(),
                (int)input.checkpointNames().size(), hl.outDir.c_str());

  int ticksRun = 0;
  {
    Application app(cfg);
    RunConfig run;
    run.maxTicks = hl.maxTicks;
    ticksRun = app.run(run);
  }
  harness.finish(ticksRun);
  return 0;
}
#else

int main() {
  debuglog::enableAnsiColors();
  Application app(AppConfig{}); // seed 0: a new world from the clock
  app.run();
  return 0;
}
#endif
