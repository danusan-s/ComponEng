#include "componeng/editor/entity_panel_system.hpp"

#include "componeng/editor/editor_selection.hpp"

#include "componeng/ecs/world.hpp"
#include "componeng/events/entity_event.hpp"
#include "componeng/ui/debug_ui.hpp"

#include "imgui/imgui.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace componeng::editor {

void EntityPanelSystem::onUpdate(const componeng::ecs::SystemState &state) {
  if constexpr (!componeng::ui::DebugUI::kEnabled) {
    return;
  }

  componeng::ecs::World &world = *state.world;
  componeng::editor::EditorSelection &selection =
      world.getResource<componeng::editor::EditorSelection>();

  // Entity IDs are recycled, so a destroyed entity must not stay selected.
  for (const auto &event :
       world.getEvents<componeng::events::EntityDestroyEvent>()) {
    if (selection.entity == event.entity) {
      selection.entity = componeng::ecs::INVALID_ENTITY;
    }
  }

  if (!componeng::ui::DebugUI::beginWindow("Entities",
                                           componeng::ui::PanelSlot::LeftTop)) {
    componeng::ui::DebugUI::endWindow();
    return;
  }

  std::vector<componeng::ecs::EntityID> entities;
  for (auto item : world.query()) {
    entities.push_back(item.entity());
  }
  std::sort(entities.begin(), entities.end());

  std::vector<std::string> labels;
  labels.reserve(entities.size());
  for (const componeng::ecs::EntityID entity : entities) {
    labels.push_back("Entity " + std::to_string(entity));
  }

  int currentItem = -1;
  if (selection.entity != componeng::ecs::INVALID_ENTITY) {
    const auto it =
        std::find(entities.begin(), entities.end(), selection.entity);
    if (it != entities.end()) {
      currentItem = static_cast<int>(std::distance(entities.begin(), it));
    }
  }

  ImGui::TextUnformatted("Live entities");
  ImGui::SetNextItemWidth(-1.0f);
  if (componeng::ui::DebugUI::addListBox("##entities", labels, &currentItem)) {
    selection.entity =
        currentItem >= 0 && currentItem < static_cast<int>(entities.size())
            ? entities[static_cast<std::size_t>(currentItem)]
            : componeng::ecs::INVALID_ENTITY;
  }

  componeng::ui::DebugUI::endWindow();
}

} // namespace componeng::editor
