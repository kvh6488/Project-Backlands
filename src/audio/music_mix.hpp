#pragma once

#include <algorithm>
#include <array>

// ============================================================================
// MusicMix — which layers are heard, and how much of each
// ============================================================================
// Adaptive music by VERTICAL LAYERING: every layer is its own endless track,
// and nothing is ever cut to or from - each only grows louder or quieter
// towards what the moment asks for. So any two can overlap, which is how the
// static in a radiated room lies over the music of the things that live there.
//
// The state on screen writes a Mood every tick (what is so), and this turns it
// into levels from 0 to 1 (what is heard). It is arithmetic on a few floats and
// touches no audio, so it runs the same in a test.
//
//   SURFACE    above ground. MusicPlayer puts long silences between the tracks
//   BONES      bone mobs have noticed him: low and uneasy
//   RADIATION  creeps up on him the longer he stays among it
//   DARK       a group of dark ones, or their boss: the loud one. It pushes
//              the other two music layers down under it
//   BUZZ       the lights, everywhere below, all the time
//   STATIC     the lights failing: faint in any radiation, loud as they flicker
// ============================================================================
struct Mood {
  bool surface = false, below = false;
  bool radiated = false;
  float flicker = 0.0f; // how dark the lights have gone, 0 to 1
  int bones = 0, darks = 0; // hunting him, nearby
  bool darkBoss = false;
};

class MusicMix {
public:
  enum Layer { SURFACE, BONES, RADIATION, DARK, BUZZ, STATIC, LAYERS };
  static constexpr const char *kNames[LAYERS] = {"surface", "bones", "radiation",
                                                 "dark",    "buzz",  "static"};
  static constexpr float kCreep = 45.0f; // seconds of radiation to full
  static constexpr int kGroup = 2;       // dark ones, before the loud one starts

  void update(float dt, const Mood &mood) {
    // A fight's music holds for a while after the last of them, so that it does
    // not stop and start as they lose him and find him.
    hold(m_bonesHold, mood.bones > 0, 4.0f, dt);
    hold(m_darkHold, mood.darks >= kGroup || (mood.darkBoss && mood.darks > 0), 6.0f, dt);
    ramp(SURFACE, mood.surface, 4.0f, 3.0f, dt);
    ramp(BONES, mood.below && m_bonesHold > 0.0f, 2.5f, 5.0f, dt);
    ramp(RADIATION, mood.below && mood.radiated, kCreep, 5.0f, dt);
    ramp(DARK, mood.below && m_darkHold > 0.0f, 1.5f, 5.0f, dt);
    ramp(BUZZ, mood.below, 3.0f, 1.5f, dt);
    const float to = !mood.below || !mood.radiated ? 0.0f : 0.25f + 0.75f * mood.flicker;
    // Quick, to keep up with the flicker it is the sound of.
    m_raw[STATIC] += (to - m_raw[STATIC]) * std::min(1.0f, dt * 10.0f);
  }

  float level(Layer layer) const {
    const float under = 1.0f - 0.7f * m_raw[DARK];
    switch (layer) {
    case RADIATION: // squared: barely there at first, then plainly there
      return m_raw[layer] * m_raw[layer] * under;
    case BONES:
      return m_raw[layer] * under;
    default:
      return m_raw[layer];
    }
  }

private:
  static void hold(float &left, bool now, float seconds, float dt) {
    left = now ? seconds : std::max(0.0f, left - dt);
  }
  // Towards 1 over `up` seconds, or towards 0 over `down`.
  void ramp(Layer layer, bool on, float up, float down, float dt) {
    m_raw[layer] = std::clamp(m_raw[layer] + (on ? dt / up : -dt / down), 0.0f, 1.0f);
  }

  std::array<float, LAYERS> m_raw{};
  float m_bonesHold = 0.0f, m_darkHold = 0.0f;
};
