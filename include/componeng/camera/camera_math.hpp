#pragma once

#include "componeng/core/math/ops.hpp"
#include "componeng/core/transform_component.hpp"

#include <cmath>

namespace componeng::camera {

/** View-space basis for a camera transform whose rotation is in degrees. */
inline void viewVectors(const core::TransformComponent &transform,
                        core::Vec3 &front, core::Vec3 &right, core::Vec3 &up) {
  const float cosYaw = std::cos(core::radians(transform.rotation.y));
  const float sinYaw = std::sin(core::radians(transform.rotation.y));
  const float cosPitch = std::cos(core::radians(transform.rotation.x));
  const float sinPitch = std::sin(core::radians(transform.rotation.x));

  front.x = cosYaw * cosPitch;
  front.y = sinPitch;
  front.z = sinYaw * cosPitch;
  front = core::normalize(front);

  right = core::normalize(core::cross(front, core::Vec3(0.0f, 1.0f, 0.0f)));
  up = core::normalize(core::cross(right, front));
}

} // namespace componeng::camera
