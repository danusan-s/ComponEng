#include "componeng/ui/debug_ui.hpp"

#include "componeng/ecs/world.hpp"
#include "componeng/utils/logger.hpp"
#include "imgui/imgui.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace componeng::ui {

// The add* calls only mean something between beginFrame() and endFrame();
// outside that window (headless runs, tests) they are ignored instead of
// reaching ImGui without a frame in progress.
static bool s_frameActive = false;

// Only one window is current at a time. Panels close the previous one when
// they begin; these flags remember which End() calls are owed.
static bool s_tabBarTried = false;          // BeginTabBar was asked this frame
static bool s_tabBarOpen = false;           // and said yes: EndTabBar is owed
static bool s_tabItemOpen = false;          // inside a tab: EndTabItem is owed
static bool s_defaultWindowOpen = false;    // "Debug Info": End is owed
static bool s_panelWindowBegun = false;     // a beginWindow(): End is owed
static bool s_profilingWindowBegun = false; // "Profiling": End is owed

// Panels are placed at fixed positions and cannot be moved, resized or
// collapsed by hand. NoSavedSettings keeps ImGui from restoring old positions.
static constexpr ImGuiWindowFlags kPanelFlags =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

// The rect comes from EditorLayout, the same source the render viewport uses.
static bool beginFixedWindow(const char *title, PanelSlot slot) {
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const LayoutRect rect = EditorLayout::panel(slot, static_cast<int>(display.x),
                                              static_cast<int>(display.y));
  ImGui::SetNextWindowPos(
      ImVec2(static_cast<float>(rect.x), static_cast<float>(rect.y)),
      ImGuiCond_Always);
  ImGui::SetNextWindowSize(
      ImVec2(static_cast<float>(rect.width), static_cast<float>(rect.height)),
      ImGuiCond_Always);
  return ImGui::Begin(title, nullptr, kPanelFlags);
}

static bool anyWindowOpen() {
  return s_defaultWindowOpen || s_panelWindowBegun || s_profilingWindowBegun;
}

static void closeTabs() {
  if (s_tabItemOpen) {
    ImGui::EndTabItem();
    s_tabItemOpen = false;
  }
  if (s_tabBarOpen) {
    ImGui::EndTabBar();
    s_tabBarOpen = false;
    s_tabBarTried = false;
  }
}

static void closeWindows() {
  closeTabs();
  if (s_profilingWindowBegun) {
    ImGui::End();
    s_profilingWindowBegun = false;
  }
  if (s_panelWindowBegun) {
    ImGui::End();
    s_panelWindowBegun = false;
  }
  if (s_defaultWindowOpen) {
    ImGui::End();
    s_defaultWindowOpen = false;
  }
}

// Loose add* calls (e.g. the camera position in CameraSystem) and the FPS lines
// need a home. Open "Debug Info" lazily when none of the owned windows is
// current. Not gated on kDebugPanelsEnabled: showFps() still draws there in
// builds where the debug panels are compiled out.
static void ensureDebugWindow() {
  if (!anyWindowOpen()) {
    beginFixedWindow("Debug Info", PanelSlot::LeftDebug);
    s_defaultWindowOpen = true; // Begin() opened it even if it reported false
  }
}

void DebugUI::init(ecs::World &world, void *windowHandle) {
  LOG_INFO("Initializing UI System...");

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.FontGlobalScale = 1.5f;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  world.getRenderDevice().initImGui(windowHandle);
}

void DebugUI::shutdown(ecs::World &world) {
  LOG_INFO("Shutting down UI System...");
  world.getRenderDevice().shutdownImGui();
  ImGui::DestroyContext();
}

bool DebugUI::wantsMouseCapture() {
  if (!s_frameActive)
    return false;
  // WantCaptureMouse also turns true while any mouse button is held, which
  // would stop a viewport drag as soon as it starts. Ask whether a window is
  // actually under the cursor instead.
  return ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow |
                                ImGuiHoveredFlags_AllowWhenBlockedByPopup |
                                ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
}

bool DebugUI::wantsKeyboardCapture() {
  return s_frameActive && ImGui::GetIO().WantCaptureKeyboard;
}

bool DebugUI::wantsTextInput() {
  return s_frameActive && ImGui::GetIO().WantTextInput;
}

void DebugUI::beginFrame(ecs::World &world) {
  world.getRenderDevice().imguiNewFrame();
  ImGui::NewFrame();
  // Windows are opened on demand: one per panel, a dedicated one for the
  // profiling tabs, and "Debug Info" for loose add* calls.
  s_tabBarTried = s_tabBarOpen = s_tabItemOpen = false;
  s_defaultWindowOpen = s_panelWindowBegun = s_profilingWindowBegun = false;
  s_frameActive = true;
}

void DebugUI::endFrame(ecs::World &world) {
  s_frameActive = false;
  closeWindows();
  s_tabBarTried = s_tabBarOpen = s_tabItemOpen = false;
  ImGui::Render();
  world.getRenderDevice().imguiRender();
}

void DebugUI::showFps(float fps, float avgFps) {
  if (!s_frameActive)
    return;
  // The FPS lines belong in "Debug Info". If a panel is still current, close
  // it first so the text does not land inside that panel instead.
  if (s_panelWindowBegun || s_profilingWindowBegun)
    closeWindows();
  ensureDebugWindow();
  ImGui::Text("FPS: %.1f", fps);
  ImGui::Text("Avg FPS: %.1f", avgFps);
}

namespace detail {

void addText(const std::string &label, const std::string &value) {
  if (!s_frameActive)
    return;
  ensureDebugWindow();
  ImGui::Text("%s: %s", label.c_str(), value.c_str());
}

bool addButton(const std::string &label) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  return ImGui::Button(label.c_str());
}

bool addSelectable(const std::string &label, bool selected) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  return ImGui::Selectable(label.c_str(), selected);
}

bool addListBox(const std::string &label, const std::vector<std::string> &items,
                int *currentItem, int heightInItems) {
  if (!s_frameActive || items.empty())
    return false;
  ensureDebugWindow();
  std::vector<const char *> entries;
  entries.reserve(items.size());
  for (const std::string &item : items) {
    entries.push_back(item.c_str());
  }
  return ImGui::ListBox(label.c_str(), currentItem, entries.data(),
                        static_cast<int>(entries.size()), heightInItems);
}

void addValue(const std::string &label, float v) {
  if (!s_frameActive)
    return;
  ensureDebugWindow();
  ImGui::Text("%s: %.2f", label.c_str(), v);
}

bool addSection(const std::string &label) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  return ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
}

bool beginTab(const std::string &label) {
  if (!s_frameActive)
    return false;
  if (!s_tabBarTried) {
    // Profiling owns a dedicated window with its own tab bar, regardless of
    // whether the debug panels are enabled.
    closeWindows();
    s_tabBarTried = true;
    beginFixedWindow("Profiling", PanelSlot::BottomCenter);
    s_profilingWindowBegun = true;
    s_tabBarOpen = ImGui::BeginTabBar("##profiling_tabs");
  }
  if (!s_tabBarOpen)
    return false;
  s_tabItemOpen = ImGui::BeginTabItem(label.c_str());
  return s_tabItemOpen;
}

void endTab() {
  if (!s_frameActive || !s_tabItemOpen)
    return;
  ImGui::EndTabItem();
  s_tabItemOpen = false;
}

bool beginWindow(const std::string &title, PanelSlot slot) {
  if (!s_frameActive)
    return false;
  // ImGui has one current window at a time; close any tab bar or window the
  // previous panel left open before beginning another.
  closeWindows();
  s_panelWindowBegun = true;
  return beginFixedWindow(title.c_str(), slot);
}

void endWindow() {
  if (!s_panelWindowBegun)
    return;
  ImGui::End();
  s_panelWindowBegun = false;
}

void addVec3(const std::string &label, const core::Vec3 &v) {
  if (!s_frameActive)
    return;
  ensureDebugWindow();
  ImGui::Text("%s: (%.2f, %.2f, %.2f)", label.c_str(), v.x, v.y, v.z);
}

bool addDragFloat(const std::string &label, float *v) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  return ImGui::DragFloat(label.c_str(), v);
}

bool addDragInt(const std::string &label, int *v) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  return ImGui::DragInt(label.c_str(), v);
}

bool addDragFloats(const std::string &label, float *v, int count) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  switch (count) {
    case 2:
      return ImGui::DragFloat2(label.c_str(), v);
    case 3:
      return ImGui::DragFloat3(label.c_str(), v);
    case 4:
      return ImGui::DragFloat4(label.c_str(), v);
    default:
      return false;
  }
}

bool addTextField(const std::string &label, std::string *value) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  // ImGui needs a fixed buffer. Keep it generous for names/paths; longer
  // values can still be shown, they just cannot be edited in place.
  constexpr std::size_t kBufferSize = 512;
  std::vector<char> buffer(kBufferSize);
  std::snprintf(buffer.data(), buffer.size(), "%s", value->c_str());
  if (!ImGui::InputText(label.c_str(), buffer.data(), buffer.size()))
    return false;
  *value = buffer.data();
  return true;
}

void addSlider(const std::string &label, float *v, float min, float max) {
  if (!s_frameActive)
    return;
  ensureDebugWindow();
  ImGui::SliderFloat(label.c_str(), v, min, max);
}

bool addCheckbox(const std::string &label, bool *v) {
  if (!s_frameActive)
    return false;
  ensureDebugWindow();
  return ImGui::Checkbox(label.c_str(), v);
}

} // namespace detail

} // namespace componeng::ui
