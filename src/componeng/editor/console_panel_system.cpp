#include "componeng/editor/console_panel_system.hpp"

#include "componeng/ecs/world.hpp"
#include "componeng/editor/editor_scene_state.hpp"
#include "componeng/ui/debug_ui.hpp"

#include "imgui/imgui.h"

namespace componeng::editor {

void ConsolePanelSystem::onUpdate(const ecs::SystemState &state) {
  if constexpr (!ui::DebugUI::kEnabled) {
    return;
  }

  // The panel is still a placeholder for general editor output; scene
  // save/load messages are the first thing to use it.
  if (ui::DebugUI::beginWindow("Console", ui::PanelSlot::BottomConsole)) {
    const EditorSceneState &sceneState =
        state.world->getResource<EditorSceneState>();
    ImGui::BeginChild("##console_log", ImVec2(0.0f, 0.0f), true,
                      ImGuiWindowFlags_HorizontalScrollbar);
    for (const std::string &line : sceneState.log()) {
      ImGui::TextUnformatted(line.c_str());
    }
    ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
  }
  ui::DebugUI::endWindow();
}

} // namespace componeng::editor
