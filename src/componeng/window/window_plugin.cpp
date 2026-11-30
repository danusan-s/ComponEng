#include "componeng/window/window_plugin.hpp"

#include "componeng/core/engine.hpp"
#include "componeng/core/profiling.hpp"
#include "componeng/renderer/asset_manager.hpp"
#include "componeng/ui/debug_ui.hpp"
#include "componeng/window/window.hpp"
#ifdef COMPONENG_VULKAN
#include "componeng/renderer/backend/vulkan/vk_device.hpp"
#else
#include "componeng/renderer/backend/opengl/gl_device.hpp"
#endif
#include "componeng/resources/render_settings.hpp"
#include "componeng/resources/render_stats.hpp"
#include "componeng/ui/frame_timings.hpp"
#include "componeng/utils/logger.hpp"

#include <GLFW/glfw3.h>

#include <chrono>
#include <cmath>

namespace componeng::window {
namespace {

// The "Render Options" window contains renderer settings. They are plain
// fields read every frame, so a click takes effect on the next one.
void showSettingsWindow(ecs::World &world) {
  if (!world.hasResource<resources::RenderSettings>()) {
    return;
  }
  if (ui::DebugUI::beginWindow("Render Options", ui::PanelSlot::RightBottom)) {
    auto &settings = world.getResource<resources::RenderSettings>();
    bool fxaa = settings.antiAliasing == resources::AntiAliasing::Fxaa;
    if (ui::DebugUI::addCheckbox("FXAA", &fxaa)) {
      settings.antiAliasing =
          fxaa ? resources::AntiAliasing::Fxaa : resources::AntiAliasing::None;
    }
    ui::DebugUI::addCheckbox("Depth pre-pass", &settings.depthPrepass);
    // Quantised so dragging remakes the scene target a few times, not on
    // every frame.
    float scale = settings.renderScale;
    ui::DebugUI::addSlider("Render scale", &scale, 0.25f, 2.0f);
    settings.renderScale = std::round(scale * 20.0f) / 20.0f;
    ui::DebugUI::addCheckbox("LOD dithering", &settings.lodDither);
    ui::DebugUI::addSlider("LOD fade (s)", &settings.lodFadeSeconds, 0.0f,
                           2.0f);
  }
  ui::DebugUI::endWindow();
}

void windowedLoop(core::Engine &engine) {
  ecs::World &world = engine.world();
  Window &window = world.getResource<Window>();
  core::EngineControl &control = world.getResource<core::EngineControl>();

  double deltaTime = 0.0;
  double accumulator = 0.0;
  double lastFrame = 0.0;
  long long frameCount = 0;
  double avgFPS = 0.0;

  using Clock = std::chrono::steady_clock;
  const auto msBetween = [](Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  };
  ui::FrameTimings timings;

  while (!window.shouldClose() && !control.exitRequested) {
    double currentFrame = glfwGetTime();
    deltaTime = currentFrame - lastFrame;
    accumulator += deltaTime;
    lastFrame = currentFrame;
    frameCount++;

    if (accumulator >= 1.0) {
      avgFPS = frameCount / accumulator;
      frameCount = 0;
      accumulator = 0.0;
    }

    auto &device = world.getRenderDevice();
    renderer::AssetManager *assets =
        world.hasResource<renderer::AssetManager>()
            ? &world.getResource<renderer::AssetManager>()
            : nullptr;
    const auto cpuStart = Clock::now();

    // False skips drawing this frame (a minimised window); the game still
    // updates.
    device.beginFrame();
    ui::DebugUI::beginFrame(world);
    if constexpr (core::Profiling::kEnabled)
      device.beginGpuTimer();
    engine.update(deltaTime);
    ui::DebugUI::showFps(static_cast<float>(1.0 / deltaTime),
                         static_cast<float>(avgFPS));
    if constexpr (core::Profiling::kEnabled)
      timings.show();
    showSettingsWindow(world);
    ui::DebugUI::endFrame(world);
    if constexpr (core::Profiling::kEnabled)
      device.endGpuTimer();

    const auto cpuEnd = Clock::now();
    window.swapBuffers();
    window.pollEvents();

    device.checkErrors();
    if constexpr (core::Profiling::kEnabled) {
      const resources::RenderStats *renderStats =
          world.hasResource<resources::RenderStats>()
              ? &world.getResource<resources::RenderStats>()
              : nullptr;
      timings.record(world, assets, device, renderStats, deltaTime,
                     msBetween(cpuStart, cpuEnd),
                     msBetween(cpuEnd, Clock::now()), device.lastGpuTimeMs());
    }
  }
}

} // namespace

void WindowPlugin::build(core::Engine &engine) {
  ecs::World &world = engine.world();
  std::unique_ptr<renderer::rhi::IDevice> renderDevice =
#ifdef COMPONENG_VULKAN
      std::make_unique<renderer::vulkan::VulkanDevice>();
#else
      std::make_unique<renderer::opengl::GLDevice>();
#endif
  world.setResource<std::unique_ptr<renderer::rhi::IDevice>>(
      std::move(renderDevice));
  world.setResource<Window>(Window());
  engine.setRunner(windowedLoop);
}

void WindowPlugin::ready(ecs::World &world) {
  Window &window = world.getResource<Window>();
  window.init(world, width, height, title.c_str());
  LOG_INFO("Initialized render device");
  ui::DebugUI::init(world, window.getHandle());
}

void WindowPlugin::cleanup(ecs::World &world) {
  ui::DebugUI::shutdown(world);
  world.getResource<Window>().shutdown();
}

} // namespace componeng::window
