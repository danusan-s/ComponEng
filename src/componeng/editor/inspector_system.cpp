#include "componeng/editor/inspector_system.hpp"

#include "componeng/editor/editor_selection.hpp"

#include "componeng/ecs/world.hpp"
#include "componeng/serialization/scene_serializer.hpp"
#include "componeng/ui/debug_ui.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>

namespace componeng::editor {
namespace {

using DebugUI = componeng::ui::DebugUI;
using PanelSlot = componeng::ui::PanelSlot;
using FieldKind = componeng::serialization::FieldKind;

std::string displayValue(const nlohmann::json &value) {
  if (value.is_string())
    return value.get<std::string>();
  return value.dump();
}

int asInt(const nlohmann::json &value) {
  if (value.is_number_unsigned()) {
    const std::uint64_t v = value.get<std::uint64_t>();
    return static_cast<int>(std::min<std::uint64_t>(
        v, static_cast<std::uint64_t>(std::numeric_limits<int>::max())));
  }
  const std::int64_t v = value.get<std::int64_t>();
  return static_cast<int>(std::clamp<std::int64_t>(
      v, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}

bool allNumbers(const nlohmann::json &value) {
  return value.is_array() && std::all_of(value.begin(), value.end(),
                                         [](const nlohmann::json &item) {
                                           return item.is_number();
                                         });
}

/** Draws one JSON value, dispatching on its type with FieldKind as a hint for
 *  the cases JSON cannot express (entity references, matrices, enums). The
 *  local `value` is what the widgets edit; `commit` writes it back to the ECS.
 */
void drawJsonValue(const std::string &label, FieldKind kind,
                   nlohmann::json &value,
                   const std::function<void(const nlohmann::json &)> &commit) {
  if (kind == FieldKind::EntityRef) {
    DebugUI::addText(label, value.is_number() ? std::to_string(asInt(value))
                                              : displayValue(value));
    return;
  }

  if (value.is_boolean()) {
    bool v = value.get<bool>();
    if (DebugUI::addCheckbox(label, &v))
      commit(v);
    return;
  }
  if (value.is_number_float()) {
    float v = value.get<float>();
    if (DebugUI::addDragFloat(label, &v))
      commit(v);
    return;
  }
  if (value.is_number_integer() || value.is_number_unsigned()) {
    int v = asInt(value);
    if (DebugUI::addDragInt(label, &v))
      commit(v);
    return;
  }
  if (value.is_string()) {
    std::string v = value.get<std::string>();
    if (DebugUI::addTextField(label, &v))
      commit(v);
    return;
  }
  if (allNumbers(value)) {
    const std::size_t length = value.size();
    if (length == 2 || length == 3 || length == 4) {
      float components[4] = {0.0f, 0.0f, 0.0f, 0.0f};
      for (std::size_t i = 0; i < length; ++i)
        components[i] = value.at(i).get<float>();
      if (DebugUI::addDragFloats(label, components, static_cast<int>(length))) {
        nlohmann::json edited = nlohmann::json::array();
        for (std::size_t i = 0; i < length; ++i)
          edited.push_back(components[i]);
        commit(edited);
      }
      return;
    }
    // Matrices are shown as aligned rows rather than edited as raw floats.
    if (kind == FieldKind::Mat4 && length == 16) {
      for (std::size_t row = 0; row < 4; ++row) {
        std::string line;
        for (std::size_t col = 0; col < 4; ++col) {
          char buffer[24];
          std::snprintf(buffer, sizeof(buffer), "%9.4f",
                        value.at(row * 4 + col).get<float>());
          line += buffer;
        }
        DebugUI::addText(row == 0 ? label : "", line);
      }
      return;
    }
  }
  if (value.is_object()) {
    if (!DebugUI::addSection(label))
      return;
    nlohmann::json edited = value;
    bool changed = false;
    for (auto it = value.begin(); it != value.end(); ++it) {
      nlohmann::json child = it.value();
      drawJsonValue(it.key(), FieldKind::Nested, child,
                    [&](const nlohmann::json &childEdited) {
                      edited[it.key()] = childEdited;
                      changed = true;
                    });
    }
    if (changed)
      commit(edited);
    return;
  }
  DebugUI::addText(label, displayValue(value));
}

} // namespace

void InspectorSystem::onUpdate(const componeng::ecs::SystemState &state) {
  if constexpr (!DebugUI::kEnabled)
    return;

  componeng::ecs::World &world = *state.world;
  const componeng::editor::EditorSelection &selection =
      world.getResource<componeng::editor::EditorSelection>();

  if (!DebugUI::beginWindow("Inspector", PanelSlot::RightTop)) {
    DebugUI::endWindow();
    return;
  }

  if (selection.entity == componeng::ecs::INVALID_ENTITY) {
    DebugUI::addText("Selection", "None");
    DebugUI::endWindow();
    return;
  }

  DebugUI::addText("Entity", std::to_string(selection.entity));
  const auto components =
      componeng::serialization::SceneSerializer::inspectEntity(
          world, selection.entity);
  if (components.empty()) {
    DebugUI::addText("Components", "None");
    DebugUI::endWindow();
    return;
  }

  for (const auto &component : components) {
    if (!DebugUI::addSection(component.name))
      continue;
    if (!component.serializable || !component.values.is_object()) {
      DebugUI::addText("Fields", "No serialized fields");
      continue;
    }
    for (const auto &field : component.fields) {
      if (!component.values.contains(field.name))
        continue;
      nlohmann::json value = component.values.at(field.name);
      drawJsonValue(
          field.name, field.kind, value, [&](const nlohmann::json &edited) {
            componeng::serialization::SceneSerializer::setField(
                world, selection.entity, component.name, field.name, edited);
          });
    }
  }
  DebugUI::endWindow();
}

} // namespace componeng::editor
