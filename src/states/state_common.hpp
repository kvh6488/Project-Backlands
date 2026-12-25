#pragma once

#include "core/capture.hpp"
#include "entities/player.hpp"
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

// Debug only: full bars, sticks and a screwdriver, through the ordinary bag.
void giveKit(Player &player);

// The player, bag and vitals part of a snapshot.
void snapshotPlayer(const Player &player, const Travel &travel, Telemetry &out);
