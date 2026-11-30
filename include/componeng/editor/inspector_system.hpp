#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::editor {

/** Generic inspector for the entity in EditorSelection. It draws only the
 *  fields produced by SERIALIZABLE_COMPONENT, so any newly serializable
 *  component appears here without editor-side code. */
class InspectorSystem final : public ecs::ISystem {
public:
  void onUpdate(const ecs::SystemState &state) override;
};

} // namespace componeng::editor
