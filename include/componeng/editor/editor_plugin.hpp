#pragma once

#include "componeng/core/plugin.hpp"

namespace componeng::editor {

// Adds the camera and UI tools of the standalone scene editor.
class EditorPlugin final : public componeng::core::IPlugin {
public:
  void build(componeng::core::Engine &engine) override;
};

} // namespace componeng::editor
