#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::editor {

/** Applies queued File-menu commands after the menu bar has closed, before the
 *  rest of the editor systems read the scene. */
class EditorSceneSystem final : public ecs::ISystem {
public:
  void onUpdate(const ecs::SystemState &state) override;
};

} // namespace componeng::editor
