#include "audio/music_player.hpp"
#include "core/debug_log.hpp"
#include <string>

namespace {

// How far each is turned down (they were mastered at very different levels),
// and where to come in, past any silence at the start.
struct Setting {
  const char *file;
  float gain, start;
};
constexpr Setting kSettings[] = {
    {"surface_1", 0.90f, 0.0f},  {"surface_2", 0.67f, 1.5f}, {"surface_3", 0.45f, 0.0f},
    {"surface_4", 0.85f, 0.0f},  {"surface_5", 0.55f, 1.5f}, {"bones_1", 0.90f, 4.0f},
    {"radiation_1", 0.32f, 0.0f}, {"dark_1", 0.26f, 0.0f},   {"buzz_1", 0.035f, 0.0f},
    {"static_1", 0.24f, 0.0f},
};

} // namespace

void MusicPlayer::open() {
  if (!IsAudioDeviceReady())
    return;
  // Bigger than usual, or building a world would leave a hole in the music.
  SetAudioStreamBufferSizeDefault(16384);
  int loaded = 0;
  for (int layer = 0; layer < MusicMix::LAYERS; ++layer)
    for (int n = 1; n <= 20; ++n)
      for (const char *type : {"ogg", "mp3", "wav"}) {
        const std::string name = std::string(MusicMix::kNames[layer]) + "_" + std::to_string(n);
        const std::string path = "assets/music/" + name + "." + type;
        if (!FileExists(path.c_str()))
          continue;
        Track track;
        track.music = LoadMusicStream(path.c_str());
        if (!IsMusicReady(track.music)) {
          debuglog::log("SOUND", "could not load '%s'", path.c_str());
          continue;
        }
        track.music.looping = layer != MusicMix::SURFACE;
        track.gain = 0.5f; // one nobody has listened to yet
        PlayMusicStream(track.music);
        for (const Setting &s : kSettings)
          if (name == s.file) {
            track.gain = s.gain;
            if (s.start > 0.0f)
              SeekMusicStream(track.music, s.start);
          }
        PauseMusicStream(track.music);
        m_tracks[layer].push_back(track);
        ++loaded;
      }
  SetAudioStreamBufferSizeDefault(0);
  debuglog::log("SOUND", "%d music tracks", loaded);
}

MusicPlayer::~MusicPlayer() {
  for (auto &layer : m_tracks)
    for (Track &track : layer)
      UnloadMusicStream(track.music);
}

void MusicPlayer::sound(Track &track, float volume) {
  if (volume <= 0.001f) {
    if (track.begun)
      PauseMusicStream(track.music);
    track.begun = false;
    return;
  }
  if (!track.begun)
    ResumeMusicStream(track.music);
  track.begun = true;
  SetMusicVolume(track.music, volume * track.gain);
  UpdateMusicStream(track.music);
}

void MusicPlayer::updateSurface(float dt, float level) {
  std::vector<Track> &tracks = m_tracks[MusicMix::SURFACE];
  if (tracks.empty())
    return;
  if (m_playing >= 0) {
    Track &track = tracks[m_playing];
    sound(track, level);
    // Paused below ground is not over; stopped at its end is.
    if (track.begun && !IsMusicStreamPlaying(track.music)) {
      track.begun = false;
      m_last = m_playing;
      m_playing = -1;
      m_silence = kSilence;
    }
    return;
  }
  if (level <= 0.0f || (m_silence -= dt) > 0.0f)
    return;
  const int count = (int)tracks.size();
  m_playing = (int)(m_shuffle() % (unsigned)count);
  if (m_playing == m_last)
    m_playing = (m_playing + 1) % count;
  StopMusicStream(tracks[m_playing].music); // back to its beginning
  PlayMusicStream(tracks[m_playing].music);
}

void MusicPlayer::update(float dt, const MusicMix &mix) {
  updateSurface(dt, mix.level(MusicMix::SURFACE));
  for (int layer = MusicMix::BONES; layer < MusicMix::LAYERS; ++layer)
    if (!m_tracks[layer].empty())
      sound(m_tracks[layer].front(), mix.level((MusicMix::Layer)layer));
}
