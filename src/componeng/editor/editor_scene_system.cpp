#include "componeng/editor/editor_scene_system.hpp"

#include "componeng/camera/camera_component.hpp"
#include "componeng/camera/camera_plugin.hpp"
#include "componeng/camera/main_camera.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/editor/editor_scene_state.hpp"
#include "componeng/editor/editor_selection.hpp"
#include "componeng/renderer/transform_matrix_cache.hpp"
#include "componeng/serialization/scene_serializer.hpp"
#include "componeng/ui/debug_ui.hpp"

namespace componeng::editor {
namespace {

void resetScene(ecs::World &world) {
  serialization::SceneSerializer::clearScene(world);

  // Entity IDs are recycled, so editor-owned references must not survive.
  if (world.hasResource<EditorSelection>()) {
    world.getResource<EditorSelection>().entity = ecs::INVALID_ENTITY;
  }
  // The cache is keyed by archetype/version; a new scene reuses archetypes.
  if (world.hasResource<renderer::TransformMatrixCache>()) {
    world.getResource<renderer::TransformMatrixCache>().clear();
  }
}

bool hasValidCamera(ecs::World &world) {
  if (!world.hasResource<camera::MainCamera>()) {
    return false;
  }
  const ecs::EntityID entity = world.getResource<camera::MainCamera>().entity;
  return entity != ecs::INVALID_ENTITY &&
         world.tryReadComponent<camera::CameraComponent>(entity) != nullptr;
}

} // namespace

void EditorSceneSystem::onUpdate(const ecs::SystemState &state) {
  if constexpr (!ui::DebugUI::kEnabled) {
    return;
  }

  ecs::World &world = *state.world;
  EditorSceneState &sceneState = world.getResource<EditorSceneState>();
  const SceneCommand command = sceneState.takePending();

  switch (command.type) {
    case SceneCommandType::None:
      return;

    case SceneCommandType::New:
      resetScene(world);
      camera::createDefaultCamera(world);
      sceneState.currentPath.clear();
      sceneState.setPathBuffer({});
      sceneState.appendLog("New scene created.");
      return;

    case SceneCommandType::Load:
      // Validate before destroying anything: a malformed file must not wipe the
      // scene the user currently has open.
      if (!serialization::SceneSerializer::validate(command.path)) {
        sceneState.appendLog("Load failed: invalid or missing scene file '" +
                             command.path + "'.");
        return;
      }
      resetScene(world);
      if (!serialization::SceneSerializer::load(world, command.path)) {
        camera::createDefaultCamera(world);
        sceneState.appendLog("Load failed: could not read '" + command.path +
                             "'.");
        return;
      }
      if (!hasValidCamera(world)) {
        camera::createDefaultCamera(world);
      }
      sceneState.currentPath = command.path;
      sceneState.setPathBuffer(command.path);
      sceneState.appendLog("Loaded scene '" + command.path + "'.");
      return;

    case SceneCommandType::Save:
      if (command.path.empty()) {
        sceneState.appendLog("Save failed: no scene path set.");
        return;
      }
      if (!serialization::SceneSerializer::save(world, command.path)) {
        sceneState.appendLog("Save failed: could not write '" + command.path +
                             "'.");
        return;
      }
      sceneState.currentPath = command.path;
      sceneState.setPathBuffer(command.path);
      sceneState.appendLog("Saved scene '" + command.path + "'.");
      return;
  }
}

} // namespace componeng::editor
