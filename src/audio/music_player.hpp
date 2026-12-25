#pragma once

#include "audio/music_mix.hpp"
#include <random>
#include <raylib.h>
#include <vector>

// ============================================================================
// MusicPlayer — streams the layers of a MusicMix
// ============================================================================
// Tracks are minutes long, so they are streamed: decoded a piece at a time as
// they play, never held whole in memory. A layer at silence is paused, and
// carries on from there when it is next wanted, so a short fight does not
// always open on the same few bars.
//
// SURFACE is a playlist rather than a loop: a track, then kSilence of nothing,
// then any track but that one. Most of the time there is only the wind.
// ============================================================================
class MusicPlayer {
public:
  static constexpr float kFirst = 15.0f;    // seconds above before the first
  static constexpr float kSilence = 120.0f; // between one and the next

  ~MusicPlayer();
  void open(); // after the SoundPlayer, which opens the device
  void update(float dt, const MusicMix &mix);

private:
  struct Track {
    Music music{};
    float gain = 1.0f;
    bool begun = false;
  };
  static void sound(Track &track, float volume);
  void updateSurface(float dt, float level);

  std::vector<Track> m_tracks[MusicMix::LAYERS];
  int m_playing = -1, m_last = -1; // on the surface
  float m_silence = kFirst;
  std::mt19937 m_shuffle{std::random_device{}()}; // changes nothing in the run
};
