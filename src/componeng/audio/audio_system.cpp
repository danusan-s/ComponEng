#include "componeng/audio/audio_system.hpp"

#include "componeng/audio/audio_component.hpp"
#include "componeng/audio/audio_manager.hpp"
#include "componeng/camera/main_camera.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/core/types.hpp"
#include "componeng/ecs/world.hpp"

#include <cmath>

namespace componeng::audio {

void AudioSystem::onUpdate(const ecs::SystemState &state) {
  auto &audioManager = state.world->getResource<AudioManager>();
  if (!audioManager.isInitialized()) {
    return;
  }

  auto &mainCamera = state.world->getResource<camera::MainCamera>();
  if (state.world->hasComponent<componeng::core::TransformComponent>(
          mainCamera.entity)) {
    const auto &camTransform =
        state.world->readComponent<componeng::core::TransformComponent>(
            mainCamera.entity);
    audioManager.setListenerPosition(camTransform.position.x,
                                     camTransform.position.y,
                                     camTransform.position.z);

    float cosYaw = cos(core::radians(camTransform.rotation.y));
    float sinYaw = sin(core::radians(camTransform.rotation.y));
    float cosPitch = cos(core::radians(camTransform.rotation.x));
    float sinPitch = sin(core::radians(camTransform.rotation.x));
    core::Vec3 front;
    front.x = cosYaw * cosPitch;
    front.y = sinPitch;
    front.z = sinYaw * cosPitch;
    front = core::normalize(front);
    core::Vec3 up = core::normalize(
        core::cross(core::cross(front, core::Vec3(0.0f, 1.0f, 0.0f)), front));
    audioManager.setListenerOrientation(front.x, front.y, front.z, up.x, up.y,
                                        up.z);
  }

  state.world->query()
      .with<AudioComponent, core::TransformComponent>()
      .each([&](auto item) {
        const auto &audioView = ecs::get<AudioComponent>(item);
        const auto &transform = ecs::get<core::TransformComponent>(item);

        core::HandleID audioID = audioView.audioID;
        bool play = audioView.play;
        bool isPlaying = audioView.isPlaying;
        bool needsWrite = false;

        if (audioID == core::INVALID_HANDLE) {
          // Not registered yet: wait quietly, it may be registered later.
          if (!audioManager.hasSound(audioView.audioName)) {
            return;
          }
          audioID = audioManager.createSound(audioView.audioName,
                                             audioView.is3D, false);
          if (audioID == core::INVALID_HANDLE) {
            return;
          }
          needsWrite = true;
          if (audioView.playOnAwake) {
            play = true;
          }
        }
        if (!audioManager.isValid(audioID)) {
          return;
        }
        auto &sound = audioManager.getSound(audioID);

        sound.setVolume(audioView.volume)
            .setPitch(audioView.pitch)
            .setLooping(audioView.loop);
        if (audioView.is3D) {
          sound
              .setPosition(transform.position.x, transform.position.y,
                           transform.position.z)
              .set3D(audioView.minDistance, audioView.maxDistance);
        }

        // Follow the requested state. A sound that was playing last frame and
        // is silent now without being asked to stop has reached its end.
        const bool playing = sound.isPlaying();
        if (play && !playing) {
          if (isPlaying && !audioView.loop) {
            play = false;
            needsWrite = true;
          } else {
            audioManager.playSound(audioID);
          }
        } else if (!play && playing) {
          audioManager.stopSound(audioID);
        }
        const bool nowPlaying = sound.isPlaying();
        if (nowPlaying != isPlaying) {
          isPlaying = nowPlaying;
          needsWrite = true;
        }

        // External sound state changes are not ECS writes; only commit when a
        // component field actually changed so unchanged audio rows stay valid.
        if (needsWrite) {
          ecs::modify<AudioComponent>(item, [&](auto &audio) {
            audio.audioID = audioID;
            audio.play = play;
            audio.isPlaying = isPlaying;
          });
        }
      });

  audioManager.cleanupFinishedSounds();
}

} // namespace componeng::audio
