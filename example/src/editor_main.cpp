#include "componeng/editor/editor_plugin.hpp"
#include "componeng/audio/audio_plugin.hpp"
#include "componeng/core/default_plugins.hpp"
#include "componeng/core/engine.hpp"
#include "componeng/physics/physics_plugin.hpp"

int main() {
  componeng::core::DefaultPlugins plugins;
  plugins.disable<componeng::audio::AudioPlugin>();
  plugins.disable<componeng::physics::PhysicsPlugin>();

  componeng::core::Engine engine;
  engine.add(plugins).add(componeng::editor::EditorPlugin{}).run();
}
