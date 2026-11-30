#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::editor {

/** Lists the live entities in the "Entities" tab and writes the clicked one
 *  into the EditorSelection resource. Uses typed, public World queries only;
 *  entities with no components have no archetype and are therefore not listed.
 */
class EntityPanelSystem final : public ecs::ISystem {
public:
  void onUpdate(const ecs::SystemState &state) override;
};

} // namespace componeng::editor
