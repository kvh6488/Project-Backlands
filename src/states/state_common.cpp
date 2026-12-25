#include "states/state_common.hpp"
#include "render/theme.hpp"
#include <algorithm>
#include <cmath>

void showPlayerEvent(PlayerEvent event, UIManager &ui) {
  switch (event) {
  case PlayerEvent::MAGIC_MUSHROOM_EATEN:
    ui.showPopup("Magic mushroom consumed!", PopupType::HEADER_RAINBOW, 3.0f);
    break;
  case PlayerEvent::THIRD_MUSHROOM:
    ui.showPopup("I hope I don't trip for too long", PopupType::BOXED_BOTTOM, 4.0f);
    break;
  case PlayerEvent::TRIP_COMING:
    ui.showPopup("Wow I feel weird", PopupType::BOXED_BOTTOM, 4.0f);
    break;
  case PlayerEvent::TRIP_OVER:
    ui.showPopup("I'm glad that is over", PopupType::BOXED_BOTTOM, 4.0f);
    break;
  case PlayerEvent::MAGIC_MUSHROOM_FOUND:
    ui.showPopup("Wonder what these do?", PopupType::BOXED_BOTTOM, 4.0f);
    break;
  default:
    break;
  }
}

InputState resolveAction(InputState in, bool interact, const Player &player,
                         const World &world) {
  if (!in.action)
    return in;
  const Maze *maze = world.asMaze();
  const int door = maze ? player.facedDoor(*maze) : -1;
  if (interact)
    in.interact = true;
  else if (player.canPickUp(world))
    in.pickup = true;
  else if (door >= 0)
    (door == 0 ? in.door1 : in.door2) = true;
  else
    in.interact = true;
  return in;
}

void fight(Player &player, const UIManager &ui, const InputState &in, Vector2 aim,
           bool allowed, float dt, float &kept) {
  const ItemType selected = player.getInventory()[ui.getActiveHotbarSlot()].type;
  player.wield(isWeapon(selected) ? selected : ItemType::NONE);

  kept -= dt;
  if (in.mouseLeftPressed || in.mouseLeftDown)
    kept = Swing::kBuffer;
  if (!allowed) {
    kept = 0.0f;
    return;
  }
  if (kept <= 0.0f)
    return;
  Vector2 dir = {aim.x - player.getPosition().x, aim.y - player.getPosition().y};
  const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
  dir = len > 1.0f ? Vector2{dir.x / len, dir.y / len} : Vector2{0.0f, 1.0f};
  if (player.startSwing(dir))
    kept = 0.0f;
}

void hearPlayer(Run &run, float dt) {
  const float t = run.player.swing().time;
  if (t >= Swing::kWindup && t - dt < Swing::kWindup)
    run.sounds.push_back({"bat_swing"});
  // The first tick of it: eating began in the input phase, just before.
  const float eaten = run.player.healing() * Vitals::kHealSeconds;
  if (eaten > 0.0f && eaten < dt * 1.5f)
    run.sounds.push_back({"player_eat"});
}

PlayerPose dyingPose(float t) {
  PlayerPose pose;
  pose.spin = 90.0f * std::min(1.0f, t / 0.25f);
  return pose;
}

void drawDying(float t) {
  const float black = std::clamp((t - 0.6f) / (kDyingSeconds - 0.7f), 0.0f, 1.0f);
  if (black > 0.0f)
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(theme::ground, black));
}

void drawBlackout(const Player &player, const Travel &travel) {
  float alpha = travel.black();
  if (player.isPassingOut()) {
    const float left = player.getPassOutTimer();
    alpha = std::max(alpha, left > 5.0f ? 1.0f - (left - 5.0f) / 5.0f : left / 5.0f);
  }
  if (alpha > 0.0f) {
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  Fade(theme::ground, std::min(alpha, 1.0f)));
  }
}

void applyTravel(const Travel &travel, Player &player, PlayerRenderer &renderer,
                 float dt) {
  player.teleport(travel.position(), player.getAreaState());
  player.face(travel.facing());
  renderer.animate(dt, travel.walking());
  renderer.setPose(travel.pose());
}

void runDevClock(Run &run, DevPanel &panel, bool below) {
  if (panel.triggerSetYearDay()) {
    panel.clearSetYearDay();
    run.calendar.setYearDay(panel.requestedYearDay());
  }
  run.calendar.advance(panel.takeSkippedTicks());
  run.advance(panel.timeScale(), below);
}

void giveKit(Player &player) {
  player.vitals() = Vitals{};
  player.addItem(ItemType::STICK);
  player.addItem(ItemType::STICK);
  if (!player.hasIngredient(ItemType::SCREWDRIVER))
    player.addItem(ItemType::SCREWDRIVER);
  if (!player.hasIngredient(ItemType::BAT))
    player.addItem(ItemType::BAT);
  // The kind that heals. Topped up, so that pressing it again fills no bag.
  constexpr int kMushrooms = 5;
  while (!player.hasIngredient(ItemType::MUSHROOM, kMushrooms) &&
         player.addItem(ItemType::MUSHROOM)) {
  }
}

void snapshotPlayer(const Player &player, const Travel &travel, Telemetry &out) {
  switch (player.getFacingDirection()) {
  case FacingDirection::UP: out.facing = "UP"; break;
  case FacingDirection::DOWN: out.facing = "DOWN"; break;
  case FacingDirection::LEFT: out.facing = "LEFT"; break;
  case FacingDirection::RIGHT: out.facing = "RIGHT"; break;
  }
  out.mushroomEffect = player.getMushroomEffectStrength();
  out.passingOut = player.isPassingOut();
  out.health = player.vitals().health;
  out.stamina = player.vitals().stamina;
  out.travelling = travel.active();
  out.inventory.clear();
  const auto &bag = player.getInventory();
  for (int i = 0; i < (int)bag.size(); ++i) {
    if (bag[i].type != ItemType::NONE) {
      out.inventory.push_back({i, itemTypeId(bag[i].type), bag[i].count});
    }
  }
}
