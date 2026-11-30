#pragma once

#include "componeng/ecs/entity.hpp"

namespace componeng::editor {

/** The entity the editor panels are currently working on. Kept as a World
 *  resource so every editor system sees the same selection without depending
 *  on one another. INVALID_ENTITY means nothing is selected. */
struct EditorSelection {
  ecs::EntityID entity = ecs::INVALID_ENTITY;
};

} // namespace componeng::editor
