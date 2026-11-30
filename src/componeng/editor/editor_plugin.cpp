#include "componeng/editor/editor_plugin.hpp"

#include "componeng/editor/console_panel_system.hpp"
#include "componeng/editor/editor_camera_system.hpp"
#include "componeng/editor/editor_menu_bar_system.hpp"
#include "componeng/editor/editor_scene_state.hpp"
#include "componeng/editor/editor_scene_system.hpp"
#include "componeng/editor/editor_selection.hpp"
#include "componeng/editor/entity_panel_system.hpp"
#include "componeng/editor/inspector_system.hpp"

#include "componeng/camera/camera_plugin.hpp"
#include "componeng/camera/main_camera.hpp"
#include "componeng/core/engine.hpp"
#include "componeng/core/math/ops.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/input/input_plugin.hpp"
#include "componeng/renderer/component/material_component.hpp"
#include "componeng/renderer/component/mesh_component.hpp"
#include "componeng/renderer/render_plugin.hpp"
#include "componeng/ui/debug_ui.hpp"
#include "componeng/window/window.hpp"

#include <cmath>
#include <stdexcept>

namespace componeng::editor {
namespace {

class EditorSystem final : public componeng::ecs::ISystem {
public:
  void onUpdate(const componeng::ecs::SystemState &state) override {
    if (componeng::ui::DebugUI::beginWindow(
            "Editor", componeng::ui::PanelSlot::LeftMiddle)) {
      if (componeng::ui::DebugUI::addButton("Add Cube")) {
        addCube(*state.world);
      }
    }
    componeng::ui::DebugUI::endWindow();
  }

private:
  static void addCube(componeng::ecs::World &world) {
    const componeng::ecs::EntityID cameraEntity =
        world.getResource<componeng::camera::MainCamera>().entity;
    const componeng::core::TransformComponent &cameraTransform =
        world.readComponent<componeng::core::TransformComponent>(cameraEntity);

    const float yaw = componeng::core::radians(cameraTransform.rotation.y);
    const float pitch = componeng::core::radians(cameraTransform.rotation.x);
    const componeng::core::Vec3 forward(std::cos(yaw) * std::cos(pitch),
                                        std::sin(pitch),
                                        std::sin(yaw) * std::cos(pitch));

    const componeng::ecs::EntityID cube = world.createEntity();
    world.addComponents(
        cube,
        componeng::core::TransformComponent{
            .position = cameraTransform.position + forward * 5.0f},
        componeng::renderer::MeshComponent{.meshName = "cube"},
        componeng::renderer::MaterialComponent{.materialName =
                                                   "default_diffuse"},
        componeng::renderer::ColorComponent{
            .color = componeng::core::Vec4(0.35f, 0.75f, 1.0f, 1.0f)});
  }
};

} // namespace

void EditorPlugin::build(componeng::core::Engine &engine) {
  if constexpr (!componeng::ui::DebugUI::kEnabled) {
    throw std::logic_error("EditorPlugin requires COMPONENG_DEBUG_UI=ON");
  }
  engine.require<componeng::input::InputPlugin>();
  engine.require<componeng::renderer::RenderPlugin>();
  // Reserve the center-top for the 3D view; panels occupy the sides and bottom.
  if (engine.world().hasResource<componeng::window::Window>()) {
    engine.world().getResource<componeng::window::Window>().setEditorViewport(
        true);
  }
  engine.world().setResource(EditorSelection{});
  engine.world().setResource(EditorSceneState{});
  engine.world().registerSystem<EditorMenuBarSystem>(
      componeng::ecs::SystemGroup::Simulation);
  engine.world().registerSystem<EditorSceneSystem>(
      componeng::ecs::SystemGroup::Simulation);
  engine.world().registerSystem<EditorSystem>(
      componeng::ecs::SystemGroup::Simulation);
  engine.world().registerSystem<EditorCameraSystem>(
      componeng::ecs::SystemGroup::Simulation);
  engine.world().registerSystem<EntityPanelSystem>(
      componeng::ecs::SystemGroup::Simulation);
  engine.world().registerSystem<InspectorSystem>(
      componeng::ecs::SystemGroup::Simulation);
  engine.world().registerSystem<ConsolePanelSystem>(
      componeng::ecs::SystemGroup::Simulation);

  // ImGui has one current window at a time: the menu bar and scene commands
  // must finish before any panel opens its window. Scene commands also run
  // before systems that read entities/camera/selection.
  engine.world()
      .addSystemBefore<EditorMenuBarSystem, EditorSceneSystem, EditorSystem,
                       EditorCameraSystem, EntityPanelSystem, InspectorSystem,
                       ConsolePanelSystem>();
  engine.world()
      .addSystemBefore<EditorSceneSystem, EditorSystem, EditorCameraSystem,
                       EntityPanelSystem, InspectorSystem,
                       ConsolePanelSystem>();
}

} // namespace componeng::editor
