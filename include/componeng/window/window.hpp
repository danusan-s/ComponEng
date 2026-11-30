#pragma once

#include "componeng/renderer/backend/api/rhi/device.hpp"
#include <GLFW/glfw3.h>

namespace componeng::ecs {
class World;
}

namespace componeng::window {

/**
 * @brief Abstraction over GLFW window management and OpenGL context setup.
 *
 * Handles window creation, OpenGL initialization, viewport configuration,
 * and exposes input state. Also provides convenience methods for the
 * main loop in engine (shouldClose, swapBuffers, pollEvents).
 */
class Window {
public:
  /** How the cursor behaves while the window has focus. Runtime games capture
   *  it; the editor keeps it normal and captures only while looking. */
  enum class CursorMode { Normal, Captured };

  // Initialize GLFW, create window and OpenGL context, set up input callbacks.
  // The world must hold the render device, and stay put while the window lives
  // (the callbacks point at it); input goes to its InputState if it has one.
  // Starts in CursorMode::Normal.
  void init(ecs::World &world, int width, int height, const char *title);

  // Clean up GLFW resources and destroy window
  void shutdown();

  // Convenience methods that wrap GLFW calls for the main loop
  bool shouldClose() const;
  void swapBuffers();
  void pollEvents();

  // Safe before init(): the mode is stored and applied when the window opens.
  void setCursorMode(CursorMode mode);
  CursorMode cursorMode() const {
    return m_cursorMode;
  }

  bool isFocused() const;

  GLFWwindow *getHandle() const {
    return m_handle;
  }

  // Letterbox the render area to 16:9 inside a w x h framebuffer. With editor
  // viewport mode on, use EditorLayout's center slot instead, leaving the
  // sides and bottom free for UI panels.
  void setViewport(int w, int h);

  // Switches between the 16:9 letterbox and the editor layout. Safe before
  // init(); the mode is applied when the window opens or is resized.
  void setEditorViewport(bool enabled);
  bool editorViewport() const {
    return m_editorViewport;
  }

private:
  GLFWwindow *m_handle = nullptr;
  componeng::renderer::rhi::IDevice *m_renderDevice = nullptr;
  CursorMode m_cursorMode = CursorMode::Captured;
  bool m_editorViewport = false;
  int m_width = 0;
  int m_height = 0;
};

} // namespace componeng::window
