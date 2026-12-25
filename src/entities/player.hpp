#pragma once

#include "core/input_state.hpp"
#include "entities/body.hpp"
#include "entities/player_event.hpp"
#include "entities/swing.hpp"
#include "entities/trip.hpp"
#include "entities/vitals.hpp"
#include "world/maze.hpp"
#include "world/world.hpp"
#include "raylib.h"
#include "items/crafting_system.hpp"
#include <array>
#include <utility>
#include <vector>

// ============================================================================
// FacingDirection Enum
// ============================================================================
// Encodes the four cardinal directions the player can face.
// The integer values (0–3) map directly to spritesheet rows, so the renderer
// can use them as a direct index: sourceY = facingDirection * tileHeight.
// ============================================================================
enum class FacingDirection {
  DOWN  = 0,  // Row 0 of spritesheet
  UP    = 1,  // Row 1
  LEFT  = 2,  // Row 2
  RIGHT = 3   // Row 3
};

// ============================================================================
// Player Class
// ============================================================================
// What the input does to a Body, plus what he carries. The parts live beside
// it and know nothing of each other: Body (where, and collision), Vitals
// (health and stamina), Trip (the mushrooms) and Swing (the blow he is
// striking). What happens to him goes into one queue of PlayerEvents.
//
// Maze-only rules (doors, the room/corridor seal, the magic book) run only
// when world.asMaze() is non-null; on the surface they do not exist.
// ============================================================================



class Player {
public:
  // --- Constructor ---
  // Initializes the player at a starting position with a defined size and
  // speed.
  Player(Vector2 startPosition, AreaState startState = AreaState::CORRIDOR);

  // --- Core Methods ---

  // Updates player logic every tick (Input -> Kinematics -> Collision).
  // Both dt and the input come from the caller rather than raylib, so there
  // is one authoritative clock and one input source per tick - which is what
  // lets a test drive this with a hand-built InputState.
  void update(World &world, float dt, const InputState &in, bool canMove = true);

  // Getters
  Vector2 getPosition() const { return m_body.pos; }
  AreaState getAreaState() const { return m_body.area; }
  FacingDirection getFacingDirection() const { return m_facingDirection; }
  bool isMoving() const { return m_isMoving; }
  bool isSprinting() const { return m_sprinting; }

  // Get the number of available doors near the player
  int getAvailableDoors(const Maze& maze) const;
  // Which of them he is facing: 0 or 1 for door1 / door2. The first if he
  // faces neither, -1 if there is none.
  int facedDoor(const Maze &maze) const;

  // --- Fighting ---
  // Strikes toward `dir` with whatever wield() last named. False if his hands
  // are empty, the last swing is not over, or he is out of breath.
  bool startSwing(Vector2 dir);
  const Swing &swing() const { return m_swing; }
  void wield(ItemType weapon) { m_wielded = weapon; }
  ItemType wielded() const { return m_wielded; }

  // A blow: health, a shove, and a moment in which nothing else can land.
  // False if it came inside that moment. `cause` names it on the death screen
  // and must be a literal.
  bool takeHit(float damage, Vector2 shove, const char *cause);
  // Harm that is not a blow: a fall, radiation.
  void hurt(float damage, const char *cause) {
    m_vitals.hurt(damage);
    m_lastHarm = cause;
  }
  const char *lastHarm() const { return m_lastHarm; }
  float sinceHit() const { return m_sinceHit; }
  static constexpr float kUntouchable = 0.4f; // seconds after a blow

  // --- Inventory System ---
  // Picks up the first item within a tile. False if there was none or no room.
  // Part-way through eating something that heals: 0 to 1, or below 0 if not.
  float healing() const { return m_healTime < 0.0f ? -1.0f : m_healTime / Vitals::kHealSeconds; }

  bool pickupItem(World &world);
  // Would pickupItem take something?
  bool canPickUp(const World &world) const;
  // One of `type` into the bag, stacking first. False if the bag is full.
  bool addItem(ItemType type);
  // Takes one of `type` out of the bag, wherever it is. False if there is none.
  bool removeItem(ItemType type);
  void dropItem(World &world, int slotIndex);
  void consumeItem(int slotIndex);
  void destroyItem(int slotIndex);
  void swapSlots(int slotIndex1, int slotIndex2);
  const std::array<InventorySlot, INVENTORY_SLOTS>& getInventory() const { return m_inventory; }
  std::array<InventorySlot, INVENTORY_SLOTS>& getInventoryRef() { return m_inventory; }
  float getMushroomEffectStrength() const { return m_trip.strength(); }

  // Debug only: drive the trip directly, so what exists only at full strength
  // (the shader, the magic book) can be looked at without eating mushrooms.
  void debugForceTrip(float seconds) { m_trip.force(seconds, m_events); }
  void debugEndTrip() { m_trip.end(); }

  // --- Crafting System ---
  bool hasUnlockedRecipe(ItemType type) const;
  void unlockRecipe(ItemType type);
  bool hasIngredient(ItemType type, int count = 1) const;
  bool canCraft(const Recipe& recipe) const;
  bool craftItem(const Recipe& recipe);

  // Everything that happened since the last call, in order. Empties the queue.
  std::vector<PlayerEvent> takeEvents() { return std::exchange(m_events, {}); }
  int getLastConsumedMapId() const { return m_lastConsumedMapId; }

  bool isPassingOut() const { return m_trip.passingOut(); }
  float getPassOutTimer() const { return m_trip.blackoutLeft(); }
  bool hasPickedUpMagicBook() const { return m_hasPickedUpMagicBook; }

  void teleport(Vector2 newPos, AreaState newState);
  // Turns the player without moving - for the walk through an entrance.
  void face(FacingDirection d) { m_facingDirection = d; }

  Vitals &vitals() { return m_vitals; }
  const Vitals &vitals() const { return m_vitals; }

  // Makes a map blank again, so that using it draws it afresh. For one that
  // was made where there is nothing to draw.
  void blankMap(int mapId);

private:
  void updateHealing(float dt);
  std::array<InventorySlot, INVENTORY_SLOTS> m_inventory;
  std::vector<ItemType> m_unlockedRecipes;

  Body m_body;
  Vitals m_vitals;
  Trip m_trip;
  Swing m_swing;
  ItemType m_wielded = ItemType::NONE;
  FacingDirection m_facingDirection = FacingDirection::DOWN;
  bool m_isMoving = false; // under his own steam, this tick
  bool m_sprinting = false;
  Vector2 m_shove{0.0f, 0.0f}; // px/s, from the last blow; dies away
  float m_sinceHit = 10.0f;
  float m_healTime = -1.0f; // since he began to eat, or below 0
  int m_healSlot = 0;
  const char *m_lastHarm = "";

  std::vector<PlayerEvent> m_events;
  bool m_hasPickedUpMushroomEver = false;
  bool m_hasPickedUpMagicBook = false;
  int m_lastConsumedMapId = 0;
  int m_nextMapInstanceId = 1;

  // What pickupItem would take, and from where. The magic book lies on a
  // table rather than in a cell, so it comes back without one.
  struct Find {
    ItemType type = ItemType::NONE;
    int x = 0, y = 0;
  };
  Find findPickup(const World &world) const;
  // The doors beside him, in the order door1, door2.
  std::vector<Vector2> doorsBeside(const Maze &maze) const; // as (dx, dy)
};
