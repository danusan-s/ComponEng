#include "orbiting_sound.hpp"

#include "componeng/audio/audio_component.hpp"
#include "componeng/audio/audio_manager.hpp"
#include "componeng/camera/main_camera.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/ecs/world.hpp"

void OrbitingSound::onUpdate(const componeng::ecs::SystemState &state) {
  auto mainCamEntity =
      state.world->getResource<componeng::camera::MainCamera>().entity;
  const auto &camTransform =
      state.world->readComponent<componeng::core::TransformComponent>(
          mainCamEntity);
  auto &audioEngine =
      state.world->getResource<componeng::audio::AudioManager>();

  double time = state.world->getSimulationTime();
  state.world->query()
      .with<componeng::core::TransformComponent,
            componeng::audio::AudioComponent>()
      .each([&](auto item) {
        const auto &transform =
            componeng::ecs::get<componeng::core::TransformComponent>(item);
        (void)componeng::ecs::get<componeng::audio::AudioComponent>(item);
        float radius = 40.0f;
        float speed = 1.0f;
        float heightRange = 10.0f;
        const float x = camTransform.position.x + radius * cos(speed * time);
        const float y =
            camTransform.position.y + heightRange * sin(speed * time * 5.0f);
        const float z = camTransform.position.z + radius * sin(speed * time);

        if (transform.position.x == x && transform.position.y == y &&
            transform.position.z == z) {
          return;
        }
        componeng::ecs::modify<componeng::core::TransformComponent>(
            item, [&](auto &mutableTransform) {
              mutableTransform.position.x = x;
              mutableTransform.position.y = y;
              mutableTransform.position.z = z;
            });
      });
}
