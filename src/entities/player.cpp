#include "entities/player.hpp"
#include "items/item_database.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kWalkSpeed = 130.0f; // px a second; about 4 tiles
constexpr float kSprintSpeed = 205.0f;
constexpr float kSwingSlow = 0.55f;  // of either, while a blow is under way
constexpr float kHealSlow = 0.5f;   // and no sprinting, while he eats
constexpr float kStepIn = 150.0f;    // px a second, carried forward by the sweep

FacingDirection towards(Vector2 d, FacingDirection now) {
  if (std::abs(d.x) > std::abs(d.y))
    return d.x > 0.0f ? FacingDirection::RIGHT : FacingDirection::LEFT;
  if (std::abs(d.y) > std::abs(d.x))
    return d.y > 0.0f ? FacingDirection::DOWN : FacingDirection::UP;
  if (d.x == 0.0f)
    return now;
  // An exact diagonal: keep the way he faces if it is one of the two.
  const bool keeps = (now == FacingDirection::RIGHT && d.x > 0.0f) ||
                     (now == FacingDirection::LEFT && d.x < 0.0f) ||
                     (now == FacingDirection::DOWN && d.y > 0.0f) ||
                     (now == FacingDirection::UP && d.y < 0.0f);
  return keeps ? now : d.x > 0.0f ? FacingDirection::RIGHT : FacingDirection::LEFT;
}
} // namespace

Player::Player(Vector2 startPosition, AreaState startState) {
  m_body.pos = startPosition;
  m_body.area = startState;
}

// ============================================================================
// Update - one tick: the mushrooms, then input to velocity, then the body
// ============================================================================
// dt comes from the caller, never from raylib, so the frame loop owns the
// clock and a scripted run moves exactly as a played one does.
// ============================================================================
void Player::update(World &world, float dt, const InputState &in,
                    bool canMove) {
  m_trip.update(dt, m_events);
  m_swing.update(dt);
  m_sinceHit += dt;
  updateHealing(dt);

  Vector2 dir = {0.0f, 0.0f};
  if (canMove) {
    dir.x = (float)in.moveRight - (float)in.moveLeft;
    dir.y = (float)in.moveDown - (float)in.moveUp;
  }
  m_isMoving = dir.x != 0.0f || dir.y != 0.0f;
  m_sprinting = m_isMoving && in.sprint && !m_vitals.winded && m_healTime < 0.0f;
  m_vitals.update(dt, m_sprinting);

  float speed = m_sprinting ? kSprintSpeed : kWalkSpeed;
  if (m_swing.showing())
    speed *= kSwingSlow;
  if (m_healTime >= 0.0f)
    speed *= kHealSlow;
  // A diagonal is no faster than a straight line.
  if (dir.x != 0.0f && dir.y != 0.0f)
    speed /= std::sqrt(2.0f);

  m_facingDirection =
      towards(m_swing.showing() ? m_swing.aim : dir, m_facingDirection);

  // Doors exist only in the maze. The corridor/room seal is a wall to walking,
  // so going through one is a step across, made for him.
  if (canMove && (in.door1 || in.door2)) {
    if (const Maze *maze = world.asMaze()) {
      const std::vector<Vector2> doors = doorsBeside(*maze);
      const size_t which = in.door2 ? 1 : 0;
      if (which < doors.size()) {
        const float cell = (float)maze->getCellSize();
        m_body.pos = {(maze->toGridX(m_body.pos.x) + doors[which].x + 0.5f) * cell,
                      (maze->toGridY(m_body.pos.y) + doors[which].y + 0.5f) * cell};
        m_body.area = m_body.area == AreaState::ROOM ? AreaState::CORRIDOR
                                                     : AreaState::ROOM;
      }
    }
  }
  if (canMove && in.pickup)
    pickupItem(world);

  const float step = m_swing.sweeping() ? kStepIn : 0.0f;
  m_body.move(world, {(dir.x * speed + m_swing.aim.x * step + m_shove.x) * dt,
                      (dir.y * speed + m_swing.aim.y * step + m_shove.y) * dt});
  const float fade = std::exp(-12.0f * dt);
  m_shove = {m_shove.x * fade, m_shove.y * fade};
}

// It heals, and is gone from the bag, only at the end - and only if it is
// still where it was when he began.
void Player::updateHealing(float dt) {
  if (m_healTime < 0.0f)
    return;
  m_healTime += dt;
  if (m_vitals.dead() || !isHealing(m_inventory[m_healSlot].type)) {
    m_healTime = -1.0f;
  } else if (m_healTime >= Vitals::kHealSeconds) {
    m_healTime = -1.0f;
    m_vitals.heal(Vitals::kMushroomHeal);
    destroyItem(m_healSlot);
  }
}

bool Player::startSwing(Vector2 dir) {
  if (m_wielded == ItemType::NONE || !m_swing.ready() || isPassingOut() ||
      m_healTime >= 0.0f ||
      !m_vitals.spend(Vitals::kSwingCost))
    return false;
  m_swing.begin(dir);
  return true;
}

bool Player::takeHit(float damage, Vector2 shove, const char *cause) {
  if (m_sinceHit < kUntouchable || m_vitals.dead())
    return false;
  hurt(damage, cause);
  m_shove = shove;
  m_sinceHit = 0.0f;
  return true;
}

void Player::teleport(Vector2 newPos, AreaState newState) {
  m_body.pos = newPos;
  m_body.area = newState;
}

// ============================================================================
// Doors
// ============================================================================
std::vector<Vector2> Player::doorsBeside(const Maze &maze) const {
  const int x = maze.toGridX(m_body.pos.x), y = maze.toGridY(m_body.pos.y);
  const int other = m_body.area == AreaState::ROOM ? Maze::CELL_CORRIDOR
                                                   : Maze::CELL_ROOM;
  std::vector<Vector2> doors;
  for (Vector2 d : {Vector2{0, -1}, Vector2{0, 1}, Vector2{-1, 0}, Vector2{1, 0}})
    if (maze.getCell(x + (int)d.x, y + (int)d.y) == other)
      doors.push_back(d);
  return doors;
}

int Player::getAvailableDoors(const Maze &maze) const {
  return (int)doorsBeside(maze).size();
}

int Player::facedDoor(const Maze &maze) const {
  const std::vector<Vector2> doors = doorsBeside(maze);
  for (size_t i = 0; i < doors.size() && i < 2; ++i)
    if (towards(doors[i], m_facingDirection) == m_facingDirection)
      return (int)i;
  return doors.empty() ? -1 : 0;
}

// ============================================================================
// INVENTORY SYSTEM
// ============================================================================

bool Player::addItem(ItemType type) {
  const int maxStack = ItemDatabase::getDef(type).maxStackSize;
  // 1. Try to find an existing stack that isn't full
  for (InventorySlot &slot : m_inventory) {
    if (slot.type == type && slot.count < maxStack) {
      slot.count++;
      return true;
    }
  }
  // 2. Try to find an empty slot
  for (InventorySlot &slot : m_inventory) {
    if (slot.type == ItemType::NONE) {
      slot.type = type;
      slot.count = 1;
      return true;
    }
  }
  return false;
}

bool Player::removeItem(ItemType type) {
  for (int i = 0; i < INVENTORY_SLOTS; ++i) {
    if (m_inventory[i].type == type) {
      destroyItem(i);
      return true;
    }
  }
  return false;
}

void Player::blankMap(int mapId) {
  for (InventorySlot &slot : m_inventory)
    if (slot.type == ItemType::MAP && slot.instanceId == mapId)
      slot.instanceId = 0;
}

Player::Find Player::findPickup(const World &world) const {
  const int px = world.toGridX(m_body.pos.x), py = world.toGridY(m_body.pos.y);
  for (int y = py - 1; y <= py + 1; ++y)
    for (int x = px - 1; x <= px + 1; ++x) {
      const ItemType type = world.getItem(x, y);
      if (type != ItemType::NONE && ItemDatabase::getDef(type).isPickable)
        return {type, x, y};
    }

  // The magic book, if he faces the table it lies on. The table covers the
  // book's cell and one more: to the left in state 1, above in state 3.
  const Maze *maze = world.asMaze();
  if (maze && maze->isMagicBookSpawned()) {
    int fx = px, fy = py;
    switch (m_facingDirection) {
    case FacingDirection::UP: --fy; break;
    case FacingDirection::DOWN: ++fy; break;
    case FacingDirection::LEFT: --fx; break;
    case FacingDirection::RIGHT: ++fx; break;
    }
    const int bx = maze->getMagicBookX(), by = maze->getMagicBookY();
    const int state = maze->getItemState(bx, by);
    if ((fx == bx && fy == by) || (state == 1 && fx == bx - 1 && fy == by) ||
        (state == 3 && fx == bx && fy == by - 1))
      return {ItemType::MAGIC_BOOK_OF_MAPS, 0, 0};
  }
  return {};
}

bool Player::canPickUp(const World &world) const {
  const ItemType type = findPickup(world).type;
  if (type == ItemType::NONE)
    return false;
  const int most = ItemDatabase::getDef(type).maxStackSize;
  return std::any_of(m_inventory.begin(), m_inventory.end(), [&](const InventorySlot &s) {
    return s.type == ItemType::NONE || (s.type == type && s.count < most);
  });
}

bool Player::pickupItem(World &world) {
  const Find find = findPickup(world);
  if (find.type == ItemType::MAGIC_MUSHROOM && !m_hasPickedUpMushroomEver) {
    m_hasPickedUpMushroomEver = true;
    m_events.push_back(PlayerEvent::MAGIC_MUSHROOM_FOUND);
  }
  if (find.type == ItemType::NONE || !addItem(find.type))
    return false;
  if (find.type == ItemType::MAGIC_BOOK_OF_MAPS) {
    world.asMaze()->despawnMagicBook();
    m_hasPickedUpMagicBook = true;
  } else {
    world.setItem(find.x, find.y, ItemType::NONE);
  }
  return true;
}

void Player::dropItem(World &world, int slotIndex) {
  if (slotIndex < 0 || slotIndex >= INVENTORY_SLOTS)
    return;
  if (m_inventory[slotIndex].type == ItemType::NONE)
    return;

  int gridX = world.toGridX(m_body.pos.x);
  int gridY = world.toGridY(m_body.pos.y);

  int outX, outY;
  // Try to find nearest empty cell up to radius 2
  if (world.findNearestEmptyItemCell(gridX, gridY, 2, outX, outY)) {
    world.setItem(outX, outY, m_inventory[slotIndex].type);

    m_inventory[slotIndex].count--;
    if (m_inventory[slotIndex].count <= 0) {
      m_inventory[slotIndex].type = ItemType::NONE;
      m_inventory[slotIndex].count = 0;
    }
  }
}

void Player::consumeItem(int slotIndex) {
  if (slotIndex < 0 || slotIndex >= INVENTORY_SLOTS)
    return;
  if (m_inventory[slotIndex].type == ItemType::NONE)
    return;

  ItemType type = m_inventory[slotIndex].type;

  if (type == ItemType::MUSHROOM) {
    // Not worth wasting on a full bar.
    if (m_vitals.health < 1.0f && m_healTime < 0.0f && !isPassingOut()) {
      m_healTime = 0.0f; // updateHealing finishes it
      m_healSlot = slotIndex;
    }
  } else if (type == ItemType::MAGIC_MUSHROOM) {
    m_trip.eat(m_events);

    m_inventory[slotIndex].count--;
    if (m_inventory[slotIndex].count <= 0) {
      m_inventory[slotIndex].type = ItemType::NONE;
      m_inventory[slotIndex].count = 0;
    }
  } else if (type == ItemType::MAP) {
    if (m_inventory[slotIndex].instanceId == 0) {
      // It's a new map, draw it instantly
      m_inventory[slotIndex].instanceId = m_nextMapInstanceId++;
      m_lastConsumedMapId = m_inventory[slotIndex].instanceId;
      m_events.push_back(PlayerEvent::MAP_CRAFTED); // draws it
    } else {
      // It's already drawn, open it
      m_lastConsumedMapId = m_inventory[slotIndex].instanceId;
      m_events.push_back(PlayerEvent::MAP_OPENED);
    }
  } else if (type == ItemType::MAGIC_BOOK_OF_MAPS) {
    m_events.push_back(PlayerEvent::BOOK_OPENED);
  }
}

void Player::destroyItem(int slotIndex) {
  if (slotIndex < 0 || slotIndex >= INVENTORY_SLOTS)
    return;
  if (m_inventory[slotIndex].type == ItemType::NONE)
    return;

  m_inventory[slotIndex].count--;
  if (m_inventory[slotIndex].count <= 0) {
    m_inventory[slotIndex].type = ItemType::NONE;
    m_inventory[slotIndex].count = 0;
  }
}

void Player::swapSlots(int slotIndex1, int slotIndex2) {
  if (slotIndex1 < 0 || slotIndex1 >= INVENTORY_SLOTS ||
      slotIndex2 < 0 || slotIndex2 >= INVENTORY_SLOTS)
    return;

  // If same type, try to merge stacks
  if (m_inventory[slotIndex1].type != ItemType::NONE &&
      m_inventory[slotIndex1].type == m_inventory[slotIndex2].type) {

    int maxStack = ItemDatabase::getDef(m_inventory[slotIndex2].type).maxStackSize;
    int spaceInSlot2 = maxStack - m_inventory[slotIndex2].count;
    
    if (spaceInSlot2 > 0) {
        int amountToMove = std::min(m_inventory[slotIndex1].count, spaceInSlot2);

        m_inventory[slotIndex2].count += amountToMove;
        m_inventory[slotIndex1].count -= amountToMove;

        if (m_inventory[slotIndex1].count <= 0) {
          m_inventory[slotIndex1].type = ItemType::NONE;
          m_inventory[slotIndex1].count = 0;
        }
    }
  } else {
    // Standard swap
    std::swap(m_inventory[slotIndex1], m_inventory[slotIndex2]);
  }
}

// ============================================================================
// Crafting System Methods
// ============================================================================

bool Player::hasUnlockedRecipe(ItemType type) const {
    for (auto rt : m_unlockedRecipes) {
        if (rt == type) return true;
    }
    return false;
}

void Player::unlockRecipe(ItemType type) {
    if (!hasUnlockedRecipe(type)) {
        m_unlockedRecipes.push_back(type);
    }
}

bool Player::hasIngredient(ItemType type, int count) const {
    int totalFound = 0;
    for (const auto& slot : m_inventory) {
        if (slot.type == type) {
            totalFound += slot.count;
            if (totalFound >= count) return true;
        }
    }
    return false;
}

bool Player::canCraft(const Recipe& recipe) const {
    for (const auto& req : recipe.ingredients) {
        if (!hasIngredient(req.type, req.count)) {
            return false;
        }
    }
    
    // Check if there's an empty slot in inventory.
    // If not, the craft should fail.
    bool hasSpace = false;
    for (const auto& slot : m_inventory) {
        if (slot.type == ItemType::NONE) {
            hasSpace = true;
            break;
        }
    }
    if (!hasSpace) {
        // Also check if consuming ingredients frees up an entire slot.
        int freedSlots = 0;
        for (const auto& req : recipe.ingredients) {
            int needed = req.count;
            for (const auto& slot : m_inventory) {
                if (slot.type == req.type && slot.count == needed) {
                    freedSlots++;
                    break;
                }
            }
        }
        if (freedSlots == 0) return false;
    }

    return true;
}

bool Player::craftItem(const Recipe& recipe) {
    if (!canCraft(recipe)) return false;

    // Consume ingredients
    for (const auto& req : recipe.ingredients) {
        int remainingToConsume = req.count;
        for (auto& slot : m_inventory) {
            if (slot.type == req.type) {
                if (slot.count >= remainingToConsume) {
                    slot.count -= remainingToConsume;
                    if (slot.count == 0) slot.type = ItemType::NONE;
                    remainingToConsume = 0;
                    break;
                } else {
                    remainingToConsume -= slot.count;
                    slot.count = 0;
                    slot.type = ItemType::NONE;
                }
            }
        }
    }

    // Give result
    for (auto& slot : m_inventory) {
        if (slot.type == ItemType::NONE) {
            slot.type = recipe.result;
            slot.count = 1;
            if (recipe.result == ItemType::MAP) {
                slot.instanceId = m_nextMapInstanceId++;
                m_lastConsumedMapId = slot.instanceId;
                m_events.push_back(PlayerEvent::MAP_CRAFTED); // draws it
            }
            break;
        }
    }

    unlockRecipe(recipe.result);
    return true;
}
