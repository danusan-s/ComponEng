#include "componeng/window/window.hpp"

#include "componeng/ecs/world.hpp"
#include "componeng/input/input_state.hpp"
#include "componeng/input/raw_input_state.hpp"
#include "componeng/ui/editor_layout.hpp"
#include "componeng/utils/logger.hpp"
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>

namespace componeng::window {

// While the cursor is unlocked the position callback ignores movement, so the
// stored mouseX/Y go stale; when the cursor locks again its first event reports
// wherever the real cursor was left, which would read as one huge mouse delta.
// Set on every lock (and at start-up), cleared by that first event, which
// becomes the new baseline instead of a movement.
static bool s_rebaseMouse = true;

static bool isMouseLocked(GLFWwindow *window) {
  return glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED;
}

static ecs::World *worldOf(GLFWwindow *window) {
  return static_cast<ecs::World *>(glfwGetWindowUserPointer(window));
}

// Null when there is no world, or no input plugin to hand events to.
static input::InputState *inputOf(GLFWwindow *window) {
  ecs::World *world = worldOf(window);
  if (!world || !world->hasResource<input::InputState>())
    return nullptr;
  return &world->getResource<input::InputState>();
}

static void focusCallback(GLFWwindow *window, int focused) {
  if (focused)
    return;
  ecs::World *world = worldOf(window);
  if (!world || !world->hasResource<Window>())
    return;
  // Do not leave a hidden, locked cursor behind when the user alt-tabs away.
  world->getResource<Window>().setCursorMode(Window::CursorMode::Normal);
}

static void framebufferSizeCallback(GLFWwindow *window, int width, int height) {
  ecs::World *world = worldOf(window);
  if (!world)
    return;
  world->getResource<Window>().setViewport(width, height);
}

static void keyCallback(GLFWwindow *window, int key, int /*scancode*/,
                        int action, int /*mode*/) {
  input::InputState *input = inputOf(window);
  if (!input)
    return;
  input::RawInputState &inputState = input->current_state;

  // Keys are recorded whatever the cursor mode is: the runtime plugin needs
  // its 0/Esc bindings while unlocked, and the editor needs its own controls.
  if (key >= 0 && key < 1024) {
    if (action == GLFW_PRESS) {
      inputState.keys[key] = true;
    } else if (action == GLFW_RELEASE) {
      inputState.keys[key] = false;
    }
  }
}

static void mouseButtonCallback(GLFWwindow *window, int button, int action,
                                int /*mods*/) {
  input::InputState *input = inputOf(window);
  if (!input)
    return;
  input::RawInputState &inputState = input->current_state;

  // Recorded while the cursor is normal too: the editor starts looking on the
  // right-button press that captures it.
  if (button >= 0 && button < 8) {
    inputState.mouseButtons[button] = (action == GLFW_PRESS);
  }
}

static void scrollCallback(GLFWwindow *window, double xoffset, double yoffset) {
  input::InputState *input = inputOf(window);
  if (!input)
    return;
  input::RawInputState &inputState = input->current_state;
  inputState.scrollX += static_cast<float>(xoffset);
  inputState.scrollY += static_cast<float>(yoffset);
}

static void cursorPosCallback(GLFWwindow *window, double xposIn,
                              double yposIn) {
  if (!isMouseLocked(window))
    return;

  input::InputState *inputPtr = inputOf(window);
  if (!inputPtr)
    return;
  input::InputState &input = *inputPtr;
  input::RawInputState &inputState = input.current_state;

  float xpos = static_cast<float>(xposIn);
  float ypos = static_cast<float>(yposIn);

  if (s_rebaseMouse) {
    // Start the delta from here: the frame's previous position is the stale
    // one from before the unlock, so move it too.
    input.previous_state.mouseX = xpos;
    input.previous_state.mouseY = ypos;
    s_rebaseMouse = false;
  }

  inputState.mouseX = xpos;
  inputState.mouseY = ypos;
}

void Window::init(ecs::World &world, int width, int height, const char *title) {
  this->m_width = width;
  this->m_height = height;

  if (glfwInit() != GLFW_TRUE) {
    LOG_ERROR("Failed to initialize GLFW");
    return;
  }

#ifdef COMPONENG_VULKAN
  // Vulkan owns the surface: GLFW must not create a GL context.
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
#else
  // 4.6 core is the backend's floor: storage buffers, compute, indirect-count
  // draws and SPIR-V ingestion are core there (macOS stops at 4.1 and is not
  // supported).
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#endif

  GLFWmonitor *primaryMonitor = glfwGetPrimaryMonitor();
  if (!primaryMonitor) {
    LOG_ERROR("Failed to get primary monitor");
    glfwTerminate();
    return;
  }
  const GLFWvidmode *videoMode = glfwGetVideoMode(primaryMonitor);
  if (!videoMode) {
    LOG_ERROR("Failed to get video mode for primary monitor");
    glfwTerminate();
    return;
  }

  m_handle = glfwCreateWindow(videoMode->width, videoMode->height, title,
                              primaryMonitor, nullptr);
  if (!m_handle) {
    LOG_ERROR("Failed to create GLFW window");
    glfwTerminate();
    return;
  }

#ifndef COMPONENG_VULKAN
  glfwMakeContextCurrent(m_handle);

  glfwSwapInterval(0);
#endif

  m_renderDevice = &world.getRenderDevice();
  m_renderDevice->init(m_handle);

  glfwSetWindowUserPointer(m_handle, &world);
  glfwSetKeyCallback(m_handle, keyCallback);
  glfwSetMouseButtonCallback(m_handle, mouseButtonCallback);
  glfwSetCursorPosCallback(m_handle, cursorPosCallback);
  glfwSetScrollCallback(m_handle, scrollCallback);
  glfwSetWindowFocusCallback(m_handle, focusCallback);
  glfwSetFramebufferSizeCallback(m_handle, framebufferSizeCallback);
  setCursorMode(m_cursorMode);

  int framebufferWidth, framebufferHeight;
  glfwGetFramebufferSize(m_handle, &framebufferWidth, &framebufferHeight);
  setViewport(framebufferWidth, framebufferHeight);
}

void Window::setCursorMode(CursorMode mode) {
  m_cursorMode = mode;
  if (!m_handle)
    return;

  if (mode == CursorMode::Captured) {
    glfwSetInputMode(m_handle, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetInputMode(m_handle, GLFW_RAW_MOUSE_MOTION,
                     glfwRawMouseMotionSupported() ? GLFW_TRUE : GLFW_FALSE);
    s_rebaseMouse = true;
  } else {
    glfwSetInputMode(m_handle, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    glfwSetInputMode(m_handle, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
  }
}

bool Window::isFocused() const {
  return m_handle && glfwGetWindowAttrib(m_handle, GLFW_FOCUSED) == GLFW_TRUE;
}

void Window::setViewport(int w, int h) {
  if (!m_renderDevice || w <= 0 || h <= 0)
    return;

  if (m_editorViewport) {
    // EditorLayout is expressed in window coordinates, the same space ImGui
    // uses. Scale it to framebuffer pixels for the render device (HiDPI).
    int windowWidth = 0;
    int windowHeight = 0;
    if (m_handle)
      glfwGetWindowSize(m_handle, &windowWidth, &windowHeight);
    if (windowWidth <= 0 || windowHeight <= 0) {
      windowWidth = w;
      windowHeight = h;
    }
    const ui::LayoutRect view =
        ui::EditorLayout::viewport(windowWidth, windowHeight);
    const float scaleX = static_cast<float>(w) / windowWidth;
    const float scaleY = static_cast<float>(h) / windowHeight;
    const int glTop = windowHeight - (view.y + view.height);
    // setWindowViewport takes GL's bottom-left origin; the Vulkan backend
    // converts for itself.
    m_renderDevice->setWindowViewport(
        static_cast<int>(std::lround(view.x * scaleX)),
        static_cast<int>(std::lround(glTop * scaleY)),
        std::max(1, static_cast<int>(std::lround(view.width * scaleX))),
        std::max(1, static_cast<int>(std::lround(view.height * scaleY))));
    return;
  }

  float targetAspectRatio = 16.0f / 9.0f;
  float currentAspectRatio = static_cast<float>(w) / h;

  if (currentAspectRatio > targetAspectRatio) {
    int newWidth = static_cast<int>(h * targetAspectRatio);
    int xOffset = (w - newWidth) / 2;
    m_renderDevice->setWindowViewport(xOffset, 0, newWidth, h);
    return;
  }

  int newHeight = static_cast<int>(w / targetAspectRatio);
  int yOffset = (h - newHeight) / 2;
  m_renderDevice->setWindowViewport(0, yOffset, w, newHeight);
}

void Window::setEditorViewport(bool enabled) {
  m_editorViewport = enabled;
  if (!m_handle)
    return;
  int width = 0;
  int height = 0;
  glfwGetFramebufferSize(m_handle, &width, &height);
  setViewport(width, height);
}

void Window::shutdown() {
  // Swapchain and surface have to go before the window they belong to.
  if (m_renderDevice)
    m_renderDevice->shutdown();
  if (m_handle) {
    glfwDestroyWindow(m_handle);
    m_handle = nullptr;
  }
  glfwTerminate();
}

bool Window::shouldClose() const {
  return m_handle ? glfwWindowShouldClose(m_handle) : true;
}

void Window::swapBuffers() {
  if (m_handle && m_renderDevice)
    m_renderDevice->present(m_handle);
}

void Window::pollEvents() {
  glfwPollEvents();
}

} // namespace componeng::window
