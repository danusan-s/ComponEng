#include "componeng/input/runtime_input_system.hpp"

#include "componeng/core/engine.hpp"
#include "componeng/core/window.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/input/input_state.hpp"

#include <GLFW/glfw3.h>

namespace componeng::input {

void RuntimeInputSystem::onUpdate(const ecs::SystemState &state) {
  if (!state.world->hasResource<core::Window>() ||
      !state.world->hasResource<InputState>()) {
    return;
  }

  core::Window &window = state.world->getResource<core::Window>();
  const InputState &input = state.world->getResource<InputState>();

  // Capture once the window exists and has focus. Pressing 0 later leaves the
  // cursor unlocked until the user asks for it again.
  if (!m_started && window.isFocused()) {
    window.setCursorMode(core::Window::CursorMode::Captured);
    m_started = true;
  }

  if (input.isKeyPressed(GLFW_KEY_0)) {
    const bool captured =
        window.cursorMode() == core::Window::CursorMode::Captured;
    window.setCursorMode(captured ? core::Window::CursorMode::Normal
                                  : core::Window::CursorMode::Captured);
  }

  if (input.isKeyPressed(GLFW_KEY_ESCAPE) &&
      state.world->hasResource<core::EngineControl>()) {
    state.world->getResource<core::EngineControl>().requestExit();
  }
}

} // namespace componeng::input
