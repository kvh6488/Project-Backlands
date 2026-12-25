#pragma once

#include "raylib.h"

// ============================================================================
// InputState — one tick's worth of player intent, as a plain value
// ============================================================================
// Nothing below core/ reads the keyboard or mouse. Once per tick the frame
// loop asks an InputSource for an InputState and hands that same value to
// update() and render(). Gameplay code reads named actions ("pickup"), never
// keys ("KEY_P"), so a rebinding is a one-line change here and a test can
// drive Player::update by filling in the struct by hand.
//
// Two kinds of field, mirroring raylib's IsKeyDown / IsKeyPressed:
//   held    - true for every tick the key is down (movement)
//   pressed - true only on the tick the key went down (everything else)
//
// Same shape as RenderSettings: a POD, owned by one place, passed by
// const reference. Header-only so BACKLANDS_GAME_SOURCES needs no edit.
// ============================================================================
struct InputState {
  static constexpr int kHotbarKeys = 5; // KEY_ONE .. KEY_FIVE

  // --- held ---
  bool moveUp = false;
  bool moveDown = false;
  bool moveLeft = false;
  bool moveRight = false;
  bool sprint = false; // Shift

  // --- pressed ---
  // E: the one key for whatever is in reach. The running state turns it into
  // one of pickup, interact or a door (resolveAction), so everything below
  // that reads only those three.
  bool action = false;
  bool door1 = false;           // K
  bool door2 = false;           // L
  bool pickup = false;          // P
  bool toggleInventory = false; // I
  bool interact = false;        // O: cupboards, hatches, ladders, lifts
  bool use = false;             // F or U
  bool heal = false;            // R: the selected item, if it is one that heals
  bool place = false;           // Q
  bool toggleFullscreen = false; // F11
  bool hotbar[kHotbarKeys] = {};
  int wheel = 0; // hotbar slots to move on by: down is 1, up is -1
  // Arrow keys as edges, for inventory navigation. The same keys also feed
  // moveUp/moveDown/... as levels; which one a system reads is its gate.
  bool navUp = false;
  bool navDown = false;
  bool navLeft = false;
  bool navRight = false;

  // --- mouse, in window pixels ---
  Vector2 mouse = {0.0f, 0.0f};
  bool mouseLeftPressed = false;
  bool mouseLeftDown = false; // held
  bool mouseRightPressed = false;
};

// The only place in the shipping build that touches raylib's input API.
inline InputState pollHardwareInput() {
  InputState in;
  in.moveUp = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
  in.moveDown = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
  in.moveLeft = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT);
  in.moveRight = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);

  in.sprint = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

  in.action = IsKeyPressed(KEY_E);
  in.door1 = IsKeyPressed(KEY_K);
  in.door2 = IsKeyPressed(KEY_L);
  in.pickup = IsKeyPressed(KEY_P);
  in.toggleInventory = IsKeyPressed(KEY_I);
  in.interact = IsKeyPressed(KEY_O);
  in.use = IsKeyPressed(KEY_F) || IsKeyPressed(KEY_U);
  in.heal = IsKeyPressed(KEY_R);
  in.place = IsKeyPressed(KEY_Q);
  in.toggleFullscreen = IsKeyPressed(KEY_F11);
  for (int i = 0; i < InputState::kHotbarKeys; ++i) {
    in.hotbar[i] = IsKeyPressed(KEY_ONE + i); // KEY_ONE..KEY_NINE are contiguous
  }
  in.navUp = IsKeyPressed(KEY_UP);
  in.navDown = IsKeyPressed(KEY_DOWN);
  in.navLeft = IsKeyPressed(KEY_LEFT);
  in.navRight = IsKeyPressed(KEY_RIGHT);

  in.mouse = GetMousePosition();
  in.mouseLeftPressed = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
  in.mouseLeftDown = IsMouseButtonDown(MOUSE_LEFT_BUTTON);
  in.mouseRightPressed = IsMouseButtonPressed(MOUSE_RIGHT_BUTTON);
  return in;
}

// Where a tick's InputState comes from. The frame loop owns one of these and
// does not care whether it is the keyboard or a scripted scenario file.
class InputSource {
public:
  virtual ~InputSource() = default;
  virtual InputState sample(int tick) = 0;
  // True once the source has nothing left to say; the frame loop stops. The
  // keyboard never runs out, a scripted scenario does.
  virtual bool finished(int /*tick*/) const { return false; }
};

class HardwareInput : public InputSource {
public:
  InputState sample(int /*tick*/) override {
    InputState in = pollHardwareInput();
    // A trackpad or a smooth wheel moves in fractions of a notch. They are
    // saved up, so that a slot is always one whole notch.
    m_wheel -= GetMouseWheelMove();
    in.wheel = (int)m_wheel;
    m_wheel -= (float)in.wheel;
    return in;
  }

private:
  float m_wheel = 0.0f;
};
