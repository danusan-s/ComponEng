#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::input {

/** Handles the runtime-only window bindings. See RuntimeInputPlugin. */
class RuntimeInputSystem final : public ecs::ISystem {
public:
  void onUpdate(const ecs::SystemState &state) override;

private:
  bool m_started = false;
};

} // namespace componeng::input
