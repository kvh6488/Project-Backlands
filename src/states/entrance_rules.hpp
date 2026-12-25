#pragma once

#include "core/rng.hpp"
#include "entities/player.hpp"
#include "world/entrances.hpp"

// ============================================================================
// entrance rules — what trying an entrance does, from above and from below
// ============================================================================
// Two functions, apart from the states so the rules can be read and tested
// without a window. They pay the price (the stick, the stamina) and mark the
// entrance; saying so and going through are the state's job.
//
// FROM ABOVE
//   hatch     a stick, which stays in it, and half the stamina bar. Once.
//   vent      the screwdriver, which is kept. Once.
//   lift      nothing yet (power, later).
//   sinkhole  is not tried, it is walked into.
//
// FROM BELOW a lift opens, and so does a hatch or vent opened from above. One
// that never was has to be pushed: 35 % health and half the stamina bar for a
// 40 % chance, and a vent must be unscrewed first. If it does not give it is
// jammed from below until the next season; opening it from above still works.
// Pushing out does not count as opening it - the lid falls to again behind the
// player.
//
// SEASONS. Snow or floodwater on a hatch or vent (Entrance::shut) stops it
// being opened from above at all, and from below it must be pushed even if it
// had been opened. Snow or water also takes the stick out of a hatch
// (Overworld::setDate), so afterwards it needs a new one; an unscrewed vent
// stays unscrewed.
// ============================================================================
enum class TryResult {
  LOCKED,            // too early in the run
  BURIED,            // from above: under snow until the thaw
  FLOODED,           // from above: under water until it drains
  NEEDS_STICK,
  NEEDS_SCREWDRIVER,
  TOO_TIRED,
  OPENED,            // just now, and paid for; try again to go in
  GO_IN,
  JAMMED,            // from below: a push failed earlier this season
  PUSH_FAILED        // from below: just now, and paid for
};

inline constexpr int kPushChance = 40; // percent

inline TryResult tryFromAbove(Entrance &e, Player &player, bool unlocked) {
  if (!unlocked)
    return TryResult::LOCKED;
  if (e.shut != Shut::NO)
    return e.shut == Shut::SNOW ? TryResult::BURIED : TryResult::FLOODED;
  if (e.opened || e.type == EntranceType::LIFT)
    return TryResult::GO_IN;
  if (e.type == EntranceType::VENT) {
    if (!player.hasIngredient(ItemType::SCREWDRIVER))
      return TryResult::NEEDS_SCREWDRIVER;
  } else {
    if (!player.hasIngredient(ItemType::STICK))
      return TryResult::NEEDS_STICK;
    if (!player.vitals().spend(Vitals::kPryCost))
      return TryResult::TOO_TIRED;
    player.removeItem(ItemType::STICK);
  }
  e.opened = true;
  return TryResult::OPENED;
}

// `season` is Calendar::seasonCount().
inline TryResult tryFromBelow(Entrance &e, Player &player, int season,
                              std::mt19937 &roll) {
  if (e.canPass() || e.type == EntranceType::LIFT)
    return TryResult::GO_IN;
  if (e.jammedSeason == season)
    return TryResult::JAMMED;
  if (e.type == EntranceType::VENT && !player.hasIngredient(ItemType::SCREWDRIVER))
    return TryResult::NEEDS_SCREWDRIVER;
  if (!player.vitals().spend(Vitals::kPushStamina))
    return TryResult::TOO_TIRED;
  player.hurt(Vitals::kPushDamage, "a stuck hatch");
  if (rng::range(roll, 1, 100) <= kPushChance)
    return TryResult::GO_IN;
  e.jammedSeason = season;
  return TryResult::PUSH_FAILED;
}
