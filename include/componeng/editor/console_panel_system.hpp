#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::editor {

/** Owns the "Console" panel in the bottom bar. It starts empty; whatever the
 *  editor wants to log can be added here later without changing the layout. */
class ConsolePanelSystem final : public ecs::ISystem {
public:
  void onUpdate(const ecs::SystemState &state) override;
};

} // namespace componeng::editor
