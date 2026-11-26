#pragma once

#include "componeng/input/raw_input_state.hpp"

namespace componeng::input {

struct InputState {
  RawInputState current_state;
  RawInputState previous_state;

  bool isKeyPressed(int key) const {
    return current_state.keys[key] && !previous_state.keys[key];
  }

  bool isKeyDown(int key) const {
    return current_state.keys[key];
  }

  bool isKeyReleased(int key) const {
    return !current_state.keys[key] && previous_state.keys[key];
  }

  bool isMouseButtonDown(int button) const {
    return current_state.mouseButtons[button];
  }

  bool isMouseButtonPressed(int button) const {
    return current_state.mouseButtons[button] &&
           !previous_state.mouseButtons[button];
  }

  bool isMouseButtonReleased(int button) const {
    return !current_state.mouseButtons[button] &&
           previous_state.mouseButtons[button];
  }

  float getMouseDeltaX() const {
    return current_state.mouseX - previous_state.mouseX;
  }

  float getMouseDeltaY() const {
    return current_state.mouseY - previous_state.mouseY;
  }

  /** Wheel steps collected since the last InputBufferSystem frame. */
  float getScrollX() const {
    return current_state.scrollX;
  }

  float getScrollY() const {
    return current_state.scrollY;
  }
};

} // namespace componeng::input
