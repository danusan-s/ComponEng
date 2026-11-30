#pragma once

#include "componeng/core/types.hpp"
#include "componeng/serialization/component_serializer.hpp"

namespace componeng::renderer {

struct DirectionalLightComponent {
  constexpr static const char *component_name = "DirectionalLightComponent";

  core::Vec3 direction = core::Vec3(0.0f, -1.0f, 0.0f);
  core::Vec3 color = core::Vec3(1.0f);
};

struct PointLightComponent {
  constexpr static const char *component_name = "PointLightComponent";

  core::Vec3 position = core::Vec3(0.0f);
  core::Vec3 color = core::Vec3(1.0f);
  float intensity = 1.0f;
  float radius = 10.0f;
};

} // namespace componeng::renderer

namespace componeng::serialization {

#define DIRECTIONAL_LIGHT_COMPONENT_FIELDS(F, ctx)                             \
  F(direction, ctx)                                                            \
  F(color, ctx)

SERIALIZABLE_COMPONENT(renderer::DirectionalLightComponent,
                       DIRECTIONAL_LIGHT_COMPONENT_FIELDS)

#undef DIRECTIONAL_LIGHT_COMPONENT_FIELDS

} // namespace componeng::serialization
