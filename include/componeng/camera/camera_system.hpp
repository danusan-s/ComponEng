#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::camera {

/**
 * @brief Presentation-phase system that updates camera view and projection.
 *
 * Updates the camera entity's TransformComponent and computes the
 * view/projection matrix in CameraComponent.
 */
class CameraSystem final : public ecs::ISystem {
public:
  void onUpdate(const ecs::SystemState &state) override;
};

} // namespace componeng::camera
