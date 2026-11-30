#include "componeng/editor/editor_camera_system.hpp"

#include "componeng/camera/camera_math.hpp"
#include "componeng/camera/main_camera.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/input/input_state.hpp"
#include "componeng/ui/debug_ui.hpp"
#include "componeng/window/window.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>

namespace componeng::editor {
namespace {

constexpr float kLookSensitivity = 0.12f;
constexpr float kPitchLimit = 89.0f;
constexpr float kMinSpeed = 1.0f;
constexpr float kMaxSpeed = 250.0f;
constexpr float kBoost = 4.0f;
// One wheel notch dollies this fraction of the current fly speed, so zoom
// stays usable whether the scene is a metre or a kilometre across.
constexpr float kZoomPerNotch = 0.2f;

} // namespace

void EditorCameraSystem::onUpdate(const componeng::ecs::SystemState &state) {
  componeng::window::Window &window =
      state.world->getResource<componeng::window::Window>();
  componeng::input::InputState &input =
      state.world->getResource<componeng::input::InputState>();

  const bool overUi = componeng::ui::DebugUI::wantsMouseCapture();

  // Leaving runtime mode can leave the cursor captured. The editor only wants
  // it while the right button is down.
  if (window.cursorMode() == componeng::window::Window::CursorMode::Captured &&
      !m_looking && !input.isMouseButtonDown(GLFW_MOUSE_BUTTON_RIGHT)) {
    window.setCursorMode(componeng::window::Window::CursorMode::Normal);
  }

  if (input.isMouseButtonPressed(GLFW_MOUSE_BUTTON_RIGHT) && !overUi) {
    window.setCursorMode(componeng::window::Window::CursorMode::Captured);
    m_looking = true;
  }

  if (input.isMouseButtonReleased(GLFW_MOUSE_BUTTON_RIGHT)) {
    if (m_looking) {
      window.setCursorMode(componeng::window::Window::CursorMode::Normal);
      m_looking = false;
    }
  }

  // Esc cancels a look without closing the editor.
  if (m_looking && input.isKeyPressed(GLFW_KEY_ESCAPE)) {
    window.setCursorMode(componeng::window::Window::CursorMode::Normal);
    m_looking = false;
  }

  // A lost focus or an external mode switch can drop the capture behind our
  // back; stop applying deltas until the next press.
  if (m_looking &&
      window.cursorMode() != componeng::window::Window::CursorMode::Captured) {
    m_looking = false;
  }

  componeng::core::TransformComponent &transform =
      state.world->getComponent<componeng::core::TransformComponent>(
          state.world->getResource<componeng::camera::MainCamera>().entity);

  if (m_looking) {
    transform.rotation.y += input.getMouseDeltaX() * kLookSensitivity;
    transform.rotation.x -= input.getMouseDeltaY() * kLookSensitivity;
    transform.rotation.x =
        std::clamp(transform.rotation.x, -kPitchLimit, kPitchLimit);
  }

  componeng::core::Vec3 front, right, up;
  componeng::camera::viewVectors(transform, front, right, up);

  // Wheel dollies the camera along its view direction: the viewport zooms
  // without touching the projection, so near/far planes stay put.
  const float scroll = input.getScrollY();
  if (scroll != 0.0f && !overUi) {
    transform.position =
        transform.position + front * (scroll * m_speed * kZoomPerNotch);
  }

  if (!componeng::ui::DebugUI::wantsTextInput()) {
    float step = m_speed * state.deltaTime;
    if (input.isKeyDown(GLFW_KEY_LEFT_SHIFT) ||
        input.isKeyDown(GLFW_KEY_RIGHT_SHIFT)) {
      step *= kBoost;
    }

    if (input.isKeyDown(GLFW_KEY_W))
      transform.position = transform.position + front * step;
    if (input.isKeyDown(GLFW_KEY_S))
      transform.position = transform.position - front * step;
    if (input.isKeyDown(GLFW_KEY_D))
      transform.position = transform.position + right * step;
    if (input.isKeyDown(GLFW_KEY_A))
      transform.position = transform.position - right * step;
    if (input.isKeyDown(GLFW_KEY_SPACE))
      transform.position.y += step;
    if (input.isKeyDown(GLFW_KEY_LEFT_CONTROL))
      transform.position.y -= step;
  }

  if (componeng::ui::DebugUI::beginWindow(
          "View", componeng::ui::PanelSlot::LeftBottom)) {
    componeng::ui::DebugUI::addSlider("Fly speed", &m_speed, kMinSpeed,
                                      kMaxSpeed);
  }
  componeng::ui::DebugUI::endWindow();
}

void EditorCameraSystem::onDestroy(const componeng::ecs::SystemState &state) {
  if (state.world->hasResource<componeng::window::Window>()) {
    state.world->getResource<componeng::window::Window>().setCursorMode(
        componeng::window::Window::CursorMode::Normal);
  }
}

} // namespace componeng::editor
