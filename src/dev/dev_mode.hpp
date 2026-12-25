#pragma once

// ============================================================================
// Dev Mode — Runtime gate for the debug tooling
// ============================================================================
// The ImGui debug panel (maze stats, minimap, flashlight sliders, magic-book
// and trip forcing) is a development tool, not a game feature. Two switches
// keep it out of the way:
//
//   Backlands.exe            -> tools unavailable; F1 does nothing
//   Backlands.exe --dev      -> tools armed and visible; F1 hides/shows them
//
// This is the *runtime* gate. The compile-time one is the BACKLANDS_DEV_TOOLS
// option (the mingw-ship preset turns it off), which leaves all of dev/ and
// ImGui out of the executable.
//
// --world maze starts the run below instead of on the surface, skipping the
// walk to an entrance. --world overworld (the default) is accepted for
// symmetry, and overrides a scenario's own default, which is the maze.
//
// --day N starts the run's clock on Day N (morning) instead of Day 0, to look
// at a season without waiting for it: --day 0 is mid-spring, 10 the first day
// of summer (the maze entrances unlock), 30 the start of autumn, 60 midwinter.
//
// Header-only so no CMakeLists.txt source-list edits are needed.
// ============================================================================

#include <cstdlib>
#include <cstring>
#include <string>

namespace devmode {

// True when "--dev" appears anywhere on the command line.
inline bool enabledFromArgs(int argc, char **argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--dev") == 0) {
      return true;
    }
  }
  return false;
}

// The value of "--world": "maze", "overworld", or empty when not given.
inline std::string worldFromArgs(int argc, char **argv) {
  for (int i = 1; i < argc - 1; ++i) {
    if (std::strcmp(argv[i], "--world") == 0) {
      return argv[i + 1];
    }
  }
  return "";
}

// The N of "--day N", or -1 when absent or not a non-negative integer.
inline int startDayFromArgs(int argc, char **argv) {
  for (int i = 1; i < argc - 1; ++i) {
    if (std::strcmp(argv[i], "--day") == 0) {
      char *end = nullptr;
      long v = std::strtol(argv[i + 1], &end, 10);
      return end != argv[i + 1] && *end == '\0' && v >= 0 ? (int)v : -1;
    }
  }
  return -1;
}

} // namespace devmode
