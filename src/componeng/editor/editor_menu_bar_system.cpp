#include "componeng/editor/editor_menu_bar_system.hpp"

#include "componeng/ecs/world.hpp"
#include "componeng/editor/editor_scene_state.hpp"
#include "componeng/ui/debug_ui.hpp"

#include "imgui/imgui.h"

namespace componeng::editor {
namespace {

// Popups are opened relative to the current window's ID stack. Menu items run
// inside the File menu's window, which is gone by the time we draw dialogs, so
// OpenPopup() there would open a different ID than BeginPopupModal() sees.
// The request flags let the dialogs open from this stable, invisible host
// window instead.
constexpr ImGuiWindowFlags kDialogHostFlags =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoNav |
    ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
    ImGuiWindowFlags_NoBringToFrontOnFocus;

void drawPathPopup(EditorSceneState &state, bool justOpened) {
  if (state.popupMode == ScenePathPopupMode::None) {
    return;
  }

  bool open = true;
  if (ImGui::BeginPopupModal("Scene Path", &open,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted(state.popupMode == ScenePathPopupMode::Load
                               ? "Load scene"
                               : "Save scene as");
    ImGui::InputText("Path", state.pathBuffer.data(),
                     static_cast<int>(state.pathBuffer.size()),
                     ImGuiInputTextFlags_EnterReturnsTrue);
    if (justOpened) {
      ImGui::SetKeyboardFocusHere(-1);
    }

    const bool submit = ImGui::Button("OK") || ImGui::IsItemFocused();
    if (submit) {
      const std::string path(state.pathBuffer.data());
      if (path.empty()) {
        state.appendLog("Scene path cannot be empty.");
      } else {
        const SceneCommandType type =
            state.popupMode == ScenePathPopupMode::Load
                ? SceneCommandType::Load
                : SceneCommandType::Save;
        state.queue(type, path);
        state.popupMode = ScenePathPopupMode::None;
        ImGui::CloseCurrentPopup();
      }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      state.popupMode = ScenePathPopupMode::None;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  // Covers the title-bar close button and Escape, which ImGui handles itself.
  if (!open) {
    state.popupMode = ScenePathPopupMode::None;
  }
}

void drawAbout() {
  // No persistent flag: the Help item only queues a one-shot open request. The
  // popup's own state owns visibility from then on, so Close actually stays
  // closed.
  bool open = true;
  if (ImGui::BeginPopupModal("About ComponEng", &open,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted("ComponEng editor");
    ImGui::Separator();
    ImGui::BulletText("File: New, Load and Save Scene.");
    ImGui::BulletText("Right-drag to look, WASD to fly.");
    ImGui::BulletText("Space/Ctrl up and down, Shift boosts, wheel dollies.");
    ImGui::BulletText("Esc cancels a look without closing the editor.");
    if (ImGui::Button("Close")) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

} // namespace

void EditorMenuBarSystem::onUpdate(const ecs::SystemState &state) {
  if constexpr (!ui::DebugUI::kEnabled) {
    return;
  }

  EditorSceneState &sceneState = state.world->getResource<EditorSceneState>();

  if (ImGui::BeginMainMenuBar()) {
    if (ImGui::BeginMenu("File")) {
      if (ImGui::MenuItem("New Scene")) {
        sceneState.queue(SceneCommandType::New);
      }
      if (ImGui::MenuItem("Load Scene...")) {
        sceneState.openPathPopup(ScenePathPopupMode::Load,
                                 sceneState.currentPath);
      }
      if (ImGui::MenuItem("Save Scene")) {
        if (sceneState.currentPath.empty()) {
          sceneState.openPathPopup(ScenePathPopupMode::SaveAs,
                                   sceneState.currentPath);
        } else {
          sceneState.queue(SceneCommandType::Save);
        }
      }
      if (ImGui::MenuItem("Save Scene As...")) {
        sceneState.openPathPopup(ScenePathPopupMode::SaveAs,
                                 sceneState.currentPath);
      }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
      if (ImGui::MenuItem("About")) {
        sceneState.openAbout();
      }
      ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
  }

  // Keep the dialog host pinned and invisible. Popups opened inside it share
  // its ID stack, so OpenPopup() and BeginPopupModal() always agree.
  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(1.0f, 1.0f), ImGuiCond_Always);
  ImGui::Begin("##EditorDialogHost", nullptr, kDialogHostFlags);

  const bool pathRequested = sceneState.pathPopupRequested;
  if (pathRequested) {
    ImGui::OpenPopup("Scene Path");
    sceneState.pathPopupRequested = false;
  }
  if (sceneState.aboutPopupRequested) {
    ImGui::OpenPopup("About ComponEng");
    sceneState.aboutPopupRequested = false;
  }

  drawPathPopup(sceneState, pathRequested);
  drawAbout();

  ImGui::End();
}

} // namespace componeng::editor
