#include "audio/sound_player.hpp"
#include "core/debug_log.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

constexpr float kLoudness = 0.30f; // rms of the loudest 10 ms, of full scale

// How loud, and how many ticks before it may be heard again. The first whose
// text is in the cue's name decides.
struct Mix {
  const char *part;
  float volume;
  int gap;
};
constexpr Mix kMix[] = {
    {"bat_swing", 0.45f, 3},   {"bat_thud", 1.00f, 2},  {"bat_crack", 0.55f, 2},
    {"bat_kill", 0.70f, 2},    {"boss_kill", 1.00f, 2}, {"slam_", 1.00f, 2},
    {"player_hurt", 0.28f, 40}, {"player_", 0.60f, 12},    {"bolt_", 0.45f, 3},     {"giant_prowl", 0.60f, 60},
    {"giant_", 1.00f, 6},      {"hooded_prowl", 0.60f, 60}, {"hooded_", 0.85f, 6},
    {"_prowl", 0.30f, 24},     {"_notice", 0.55f, 7},   {"_attack", 0.40f, 5},
    {"_hurt", 0.40f, 3},       {"_die", 0.60f, 3},
};

} // namespace

std::string SoundPlayer::cueOf(const std::string &fileStem) {
  const size_t cut = fileStem.rfind('_');
  if (cut == std::string::npos || cut == 0 || cut + 1 == fileStem.size() ||
      fileStem.find_first_not_of("0123456789", cut + 1) != std::string::npos)
    return "";
  return fileStem.substr(0, cut);
}

SoundPlayer::Level SoundPlayer::levelOf(const short *samples, int count, int rate) {
  const int window = std::max(1, rate / 100);
  auto rms = [&](int from) {
    double sum = 0.0;
    const int to = std::min(count, from + window);
    for (int i = from; i < to; ++i)
      sum += (double)samples[i] * samples[i];
    return (float)std::sqrt(sum / std::max(1, to - from)) / 32768.0f;
  };
  float loudest = 0.0f;
  int peak = 1;
  for (int i = 0; i < count; ++i)
    peak = std::max(peak, std::abs((int)samples[i]));
  for (int i = 0; i < count; i += window)
    loudest = std::max(loudest, rms(i));
  Level level;
  if (loudest <= 0.0f)
    return level;
  while (level.start + window < count && rms(level.start) < loudest * 0.1f)
    level.start += window;
  // Never so far that its highest peak is clipped.
  level.gain = std::min(kLoudness / loudest, 32000.0f / (float)peak);
  return level;
}

float SoundPlayer::nearness(Vector2 offset) {
  const float far = std::sqrt(offset.x * offset.x + offset.y * offset.y) / 260.0f;
  return 1.0f / (1.0f + far * far);
}

void SoundPlayer::open() {
  InitAudioDevice();
  m_open = IsAudioDeviceReady();
  if (!m_open) {
    debuglog::log("SOUND", "no audio device - playing silent");
    return;
  }
  FilePathList files = LoadDirectoryFiles("assets/sounds");
  int loaded = 0;
  for (unsigned i = 0; i < files.count; ++i) {
    const std::string name = cueOf(GetFileNameWithoutExt(files.paths[i]));
    if (name.empty())
      continue;
    Wave wave = LoadWave(files.paths[i]);
    if (!wave.data) {
      debuglog::log("SOUND", "could not load '%s'", files.paths[i]);
      continue;
    }
    WaveFormat(&wave, 44100, 16, 1);
    const Level level = levelOf((short *)wave.data, (int)wave.frameCount, 44100);
    short *samples = (short *)wave.data;
    for (unsigned s = 0; s < wave.frameCount; ++s)
      samples[s] = (short)((float)samples[s] * level.gain);
    // Trimmed by looking at it from further in; LoadSoundFromWave copies what
    // it is given. Not WaveCrop: raylib 5.0's leaves the old length behind, and
    // the load then reads past the end.
    Wave audible = wave;
    audible.data = samples + level.start;
    audible.frameCount -= (unsigned)level.start;

    Take take;
    take.source = LoadSoundFromWave(audible);
    UnloadWave(wave);
    for (Sound &voice : take.voices)
      voice = LoadSoundAlias(take.source);
    Cue &cue = m_cues[name];
    for (const Mix &mix : kMix)
      if (name.find(mix.part) != std::string::npos) {
        cue.volume = mix.volume;
        cue.gap = mix.gap;
        break;
      }
    cue.takes.push_back(take);
    ++loaded;
  }
  UnloadDirectoryFiles(files);
  debuglog::log("SOUND", "%d sounds for %d cues", loaded, (int)m_cues.size());
}

SoundPlayer::~SoundPlayer() {
  if (!m_open)
    return;
  for (auto &[name, cue] : m_cues)
    for (Take &take : cue.takes) {
      for (Sound &voice : take.voices)
        UnloadSoundAlias(voice);
      UnloadSound(take.source);
    }
  CloseAudioDevice();
}

// Its own scatter, not one of the run's streams: what is heard must never
// change what happens.
unsigned SoundPlayer::roll() {
  unsigned h = ++m_rolls * 2654435761u;
  h ^= h >> 15;
  h *= 2246822519u;
  return h ^ (h >> 13);
}

void SoundPlayer::play(const std::vector<SoundCue> &cues) {
  ++m_tick;
  if (!m_open)
    return;
  for (const SoundCue &heard : cues) {
    const auto it = m_cues.find(heard.name);
    if (it == m_cues.end())
      continue;
    Cue &cue = it->second;
    const float volume = cue.volume * nearness(heard.offset);
    if (m_tick - cue.lastTick < cue.gap || volume < 0.02f)
      continue;
    cue.lastTick = m_tick;
    // Any take but the last one, a little higher or lower each time.
    int pick = (int)(roll() % cue.takes.size());
    if (pick == cue.lastTake)
      pick = (pick + 1) % (int)cue.takes.size();
    cue.lastTake = pick;
    Take &take = cue.takes[pick];
    Sound &voice = take.voices[take.next];
    take.next = (take.next + 1) % kVoices;
    SetSoundVolume(voice, volume);
    SetSoundPitch(voice, heard.pitch * (0.94f + 0.12f * (float)(roll() & 255u) / 255.0f));
    // In raylib 5.0 a pan of 1 is the LEFT ear.
    SetSoundPan(voice, 0.5f - 0.3f * std::clamp(heard.offset.x / 400.0f, -1.0f, 1.0f));
    PlaySound(voice);
  }
}
