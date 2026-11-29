#pragma once

#include "componeng/ecs/system.hpp"

namespace componeng::editor {

/** Free-fly viewport camera. RMB looks, WASD moves, Q/E goes down/up, Shift
 *  boosts, and the wheel changes speed. The editor app has no gameplay systems,
 *  so this owns the main camera. */
class EditorCameraSystem final : public componeng::ecs::ISystem {
public:
  void onUpdate(const componeng::ecs::SystemState &state) override;
  void onDestroy(const componeng::ecs::SystemState &state) override;

private:
  float m_speed = 12.0f;
  bool m_looking = false;
};

} // namespace componeng::editor
