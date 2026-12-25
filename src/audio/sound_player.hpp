#pragma once

#include "audio/sound_cue.hpp"
#include <map>
#include <raylib.h>
#include <string>
#include <vector>

// ============================================================================
// SoundPlayer — turns the tick's cues into sound
// ============================================================================
// Every file in assets/sounds/ is loaded once and filed under its cue, so
// another take of a sound is another file and no code.
//
// LEVELLING. The files come from different packs. Some are four times as loud
// as others, and some begin with a tenth of a second of silence, which would
// make every blow land late. So each is trimmed to where it starts and scaled
// to one loudness (that of its loudest 10 ms, which is close to what the ear
// judges a short sound by). How loud a cue should then be is one table, kMix.
//
// VOICES. A Sound can only play once at a time: starting it again cuts it off.
// Each file therefore gets kVoices aliases, which share its samples, used in
// turn. A cue also has a gap before it may sound again, or a room of ten that
// notices him together would be one wall of noise.
// ============================================================================
class SoundPlayer {
public:
  ~SoundPlayer();
  // Opens the device and loads. Without a device it stays silent.
  void open();
  // Once a tick, with what made a noise in it.
  void play(const std::vector<SoundCue> &cues);

  // "bones_die_2" -> "bones_die"; empty if it is not named like one.
  static std::string cueOf(const std::string &fileStem);
  // Where a sound starts, and what to multiply it by. Pure, for the tests.
  struct Level {
    int start = 0;
    float gain = 1.0f;
  };
  static Level levelOf(const short *samples, int count, int rate);
  // 1 beside him, falling away with distance.
  static float nearness(Vector2 offset);

private:
  static constexpr int kVoices = 3;
  struct Take {
    Sound source{};
    Sound voices[kVoices]{};
    int next = 0;
  };
  struct Cue {
    std::vector<Take> takes;
    float volume = 1.0f;
    int gap = 3;          // ticks
    int lastTick = -1000;
    int lastTake = -1;
  };
  unsigned roll();

  std::map<std::string, Cue> m_cues;
  bool m_open = false;
  int m_tick = 0;
  unsigned m_rolls = 0;
};
