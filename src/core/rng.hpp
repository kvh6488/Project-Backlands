#pragma once

#include <cstdint>
#include <random>

// ============================================================================
// rng — one independent random stream per system
// ============================================================================
// A generator is a queue of numbers. If two systems pull from the same queue,
// each one's rolls depend on how often the other pulled: add a mob that rolls
// once a tick and every later book spawn in a pinned seed changes. So every
// system gets a queue of its own, and what it rolls depends only on the run's
// seed and on that system's own history.
//
// DERIVING THE SEEDS. The streams must be unrelated although they all start
// from one number, and mt19937s given neighbouring seeds are not a safe bet
// for that. streamSeed packs (run seed, stream id, index) into 64 bits and runs
// SplitMix64's finaliser over them - a bijective bit mixer in which flipping
// one input bit flips about half the output bits.
//
// The ids are part of what a seed means: append new ones, never renumber.
//
// raylib's GetRandomValue is off limits in gameplay code. It is one hidden
// global stream shared by everybody, and raylib seeds it from the clock.
// ============================================================================
namespace rng {

enum class Stream : uint32_t {
  MAZE_SHIFT = 1,        // index = which shift; a fresh stream for each
  MAGIC_BOOK = 2,        // the 1-in-3 roll and the choice of table
  PASS_OUT = 3,          // which room the player wakes in
  RADIATION_FLICKER = 4, // when the lights fail, and how they jitter
  ENTRANCES = 5,         // how many, and where on the island they stand
  SCREWDRIVERS = 6,      // which cupboards hold one
  PUSH = 7,              // does a shut hatch or vent give way from below
  WEATHER = 8,           // index = the season: when its event comes
  DROUGHT = 9,           // index = the summer: is it dry, what does it expose
  STICK_SNAP = 10,       // does the stick in a hatch snap in a storm
  LANDMARKS = 11,        // which, and where on the island they stand
  MOBS = 12,             // index = maze shifts: who lives where, and their whims
  NEXT_RUN = 13,         // the seed of the run after this one
};

inline uint32_t streamSeed(uint32_t runSeed, Stream stream,
                           uint32_t index = 0) {
  uint64_t z = ((uint64_t)runSeed << 32) ^ ((uint64_t)stream << 24) ^ index;
  z += 0x9E3779B97F4A7C15ull;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return (uint32_t)(z ^ (z >> 31));
}

inline std::mt19937 make(uint32_t runSeed, Stream stream, uint32_t index = 0) {
  return std::mt19937(streamSeed(runSeed, stream, index));
}

// Uniform integer in [lo, hi], both ends included.
inline int range(std::mt19937 &gen, int lo, int hi) {
  return std::uniform_int_distribution<int>(lo, hi)(gen);
}

// The long-lived gameplay streams, owned by the Run so that they carry on
// across a world change. World generation is not here: a world is a pure
// function of the seed, so it makes its own generators (see Underworld).
struct Streams {
  explicit Streams(uint32_t runSeed)
      : magicBook(make(runSeed, Stream::MAGIC_BOOK)),
        passOut(make(runSeed, Stream::PASS_OUT)),
        radiationFlicker(make(runSeed, Stream::RADIATION_FLICKER)),
        push(make(runSeed, Stream::PUSH)),
        stickSnap(make(runSeed, Stream::STICK_SNAP)) {}

  std::mt19937 magicBook;
  std::mt19937 passOut;
  std::mt19937 radiationFlicker;
  std::mt19937 push;
  std::mt19937 stickSnap;
};

} // namespace rng
