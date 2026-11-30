#include "componeng/camera/camera_system.hpp"

#include "componeng/camera/camera_component.hpp"
#include "componeng/camera/camera_math.hpp"
#include "componeng/camera/main_camera.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/core/types.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/ui/debug_ui.hpp"

namespace componeng::camera {

void CameraSystem::onUpdate(const ecs::SystemState &state) {
  ecs::EntityID mainCameraEntity =
      state.world->getResource<MainCamera>().entity;

  const core::TransformComponent &transform =
      state.world->readComponent<core::TransformComponent>(mainCameraEntity);

  CameraComponent &camera =
      state.world->getComponent<CameraComponent>(mainCameraEntity);

  core::Vec3 front, right, up;
  viewVectors(transform, front, right, up);

  core::Mat4 viewMatrix =
      lookAt(transform.position, transform.position + front, up);

  // Rotation-only view matrix (no translation) for skybox rendering.
  core::Mat4 skyViewMatrix = lookAt(core::Vec3(0.0f, 0.0f, 0.0f), front, up);

  // The editor viewport is only the center of the window, so derive the
  // projection aspect from the render area rather than assuming 16:9.
  const auto viewExtent = state.world->getRenderDevice().windowViewportExtent();
  if (viewExtent.height > 0) {
    camera.aspectRatio = static_cast<float>(viewExtent.width) /
                         static_cast<float>(viewExtent.height);
  }

  core::Mat4 projectionMatrix =
      core::perspective(core::radians(camera.fov), camera.aspectRatio,
                        camera.nearPlane, camera.farPlane);

  camera.viewProjectionMatrix = projectionMatrix * viewMatrix;
  camera.viewMatrix = skyViewMatrix;
  camera.projectionMatrix = projectionMatrix;

  ui::DebugUI::addVec3("Camera Position", transform.position);
}

} // namespace componeng::camera
