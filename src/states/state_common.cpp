#include "states/state_common.hpp"
#include "render/theme.hpp"
#include <algorithm>

void showPlayerEvents(Player &player, UIManager &ui) {
  if (player.pollEventMushroomConsumed()) {
    ui.showPopup("Magic mushroom consumed!", PopupType::HEADER_RAINBOW, 3.0f);
  }
  if (player.pollEventMushroomThree()) {
    ui.showPopup("I hope I don't trip for too long", PopupType::BOXED_BOTTOM,
                 4.0f);
  }
  if (player.pollEventMushroomWeird()) {
    ui.showPopup("Wow I feel weird", PopupType::BOXED_BOTTOM, 4.0f);
  }
  if (player.pollEventMushroomOver()) {
    ui.showPopup("I'm glad that is over", PopupType::BOXED_BOTTOM, 4.0f);
  }
  if (player.pollEventMushroomFirstPickup()) {
    ui.showPopup("Wonder what these do?", PopupType::BOXED_BOTTOM, 4.0f);
  }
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
