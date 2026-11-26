#pragma once

#include "componeng/core/plugin.hpp"

namespace componeng::input {

// Desktop runtime bindings: captures the cursor on the first simulation frame,
// 0 toggles capture, and Esc asks the engine to exit. The system lives in the
// Simulation group, which editor mode skips, so an editor gets neither binding.
class RuntimeInputPlugin final : public core::IPlugin {
public:
  void build(core::Engine &engine) override;
};

} // namespace componeng::input
