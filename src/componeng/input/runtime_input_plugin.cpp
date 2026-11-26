#include "componeng/input/runtime_input_plugin.hpp"

#include "componeng/core/engine.hpp"
#include "componeng/core/window_plugin.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/input/input_plugin.hpp"
#include "componeng/input/runtime_input_system.hpp"

namespace componeng::input {

void RuntimeInputPlugin::build(core::Engine &engine) {
  engine.require<core::WindowPlugin>();
  engine.require<InputPlugin>();
  engine.world().registerSystem<RuntimeInputSystem>(
      ecs::SystemGroup::Simulation);
}

} // namespace componeng::input
