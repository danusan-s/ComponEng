#include "componeng/editor/console_panel_system.hpp"

#include "componeng/ui/debug_ui.hpp"

namespace componeng::editor {

void ConsolePanelSystem::onUpdate(const ecs::SystemState &) {
  if constexpr (!ui::DebugUI::kEnabled) {
    return;
  }

  // Placeholder panel: the layout reserves the bottom bar for it now, and the
  // actual console contents can be added here later.
  if (ui::DebugUI::beginWindow("Console", ui::PanelSlot::BottomConsole)) {
  }
  ui::DebugUI::endWindow();
}

} // namespace componeng::editor
