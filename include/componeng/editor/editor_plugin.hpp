#pragma once

#include "componeng/core/plugin.hpp"

namespace componeng::editor {

// Adds a small in-app scene editor and selects editor system execution mode.
class EditorPlugin final : public componeng::core::IPlugin {
public:
  void build(componeng::core::Engine &engine) override;
};

} // namespace componeng::editor
