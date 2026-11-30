#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::editor {

/** Draws the editor's top menu bar. File actions are queued in
 *  EditorSceneState; the ECS work happens in EditorSceneSystem. */
class EditorMenuBarSystem final : public ecs::ISystem {
public:
  void onUpdate(const ecs::SystemState &state) override;
};

} // namespace componeng::editor
