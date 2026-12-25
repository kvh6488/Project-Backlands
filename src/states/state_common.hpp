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

// Puts up the popup for one of the player's events, if it means the same thing
// in either world. World-specific events are answered by their state.
void showPlayerEvent(PlayerEvent event, UIManager &ui);

// Turns the one action key into what it does here, in this order: `interact`
// if something in front of him takes it, the item at his feet, then a door.
InputState resolveAction(InputState in, bool interact, const Player &player,
                         const World &world);

// Puts the selected slot's item in his hand if it is a weapon, and nothing if
// it is not, and swings it at `aim`, a world point, while the button is down. `kept` is the caller's memory of a click that came too early.
void fight(Player &player, const UIManager &ui, const InputState &in, Vector2 aim,
           bool allowed, float dt, float &kept);

// Leaves the cues for his bat cutting the air, and for eating. Call once a tick, after
// Player::update.
void hearPlayer(Run &run, float dt);

// Seconds from the last blow to the death screen, and how black it is by then.
inline constexpr float kDyingSeconds = 1.8f;
// The player going down: the pose for `t` seconds after, and the dark over it.
PlayerPose dyingPose(float t);
void drawDying(float t);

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
