#pragma once

#include "core/capture.hpp"
#include "core/dev_panel.hpp"
#include "entities/player.hpp"
#include "states/run.hpp"
#include "states/travel.hpp"
#include "ui/ui_manager.hpp"

// ============================================================================
// What both worlds' states do the same way
// ============================================================================

// Puts up the popups for the player's own events - the ones that mean the
// same thing in either world. World-specific events stay with their state.
void showPlayerEvents(Player &player, UIManager &ui);

// Darkens the whole window for a blackout or a trip through an entrance.
// Window space, after the blit and before the UI.
void drawBlackout(const Player &player, const Travel &travel);

// Moves and poses the player from `travel`. Call instead of Player::update.
void applyTravel(const Travel &travel, Player &player, PlayerRenderer &renderer,
                 float dt);

// One tick of the run's clock, at the debug panel's speed and with any jump it
// asked for. `below`: see Run::advance.
void runDevClock(Run &run, DevPanel &panel, bool below);

// Debug only: full bars, sticks and a screwdriver, through the ordinary bag.
void giveKit(Player &player);

// The player, bag and vitals part of a snapshot.
void snapshotPlayer(const Player &player, const Travel &travel, Telemetry &out);
