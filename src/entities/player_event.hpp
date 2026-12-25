#pragma once

// ============================================================================
// PlayerEvent — things that happened to the player this tick
// ============================================================================
// The player never touches the UI. It appends to one queue, and whichever
// state is running takes the whole queue once a tick and answers what it
// cares about. Taking empties it, so an event one world ignores cannot go off
// later in the other - which one flag per event used to allow.
// ============================================================================
enum class PlayerEvent {
  MAGIC_MUSHROOM_FOUND, // the first of the run
  MAGIC_MUSHROOM_EATEN,
  THIRD_MUSHROOM,
  TRIP_COMING, // starting to fade in
  TRIP_FULL,
  TRIP_OVER,
  PASSED_OUT, // the middle of the blackout: move him now
  BOOK_OPENED,
  MAP_CRAFTED, // Player::getLastConsumedMapId says which, as for MAP_OPENED
  MAP_OPENED,
};
