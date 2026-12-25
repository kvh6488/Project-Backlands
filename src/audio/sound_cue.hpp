#pragma once

#include <raylib.h>
#include <string>

// ============================================================================
// SoundCue — "this made a noise", as data
// ============================================================================
// The rules never play anything. Whatever makes a noise leaves a cue in
// Run::sounds, and Application hands the tick's cues to the SoundPlayer - so a
// test or a headless run works the same with no audio device, and can count
// what would have been heard.
// ============================================================================
struct SoundCue {
  std::string name;          // assets/sounds/<name>_<n>.ogg, any n
  Vector2 offset{0.0f, 0.0f}; // px, from the player's ears
  float pitch = 1.0f;
};
