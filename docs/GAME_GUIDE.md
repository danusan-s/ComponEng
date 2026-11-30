# ComponEng — Game Development Guide

This is a hands-on guide to building a game with ComponEng, a C++23 ECS-based engine
using the OpenGL 4.6 or Vulkan 1.3 backend. It walks through the full pipeline: project setup, the game entry
point, components, systems, queries, resources, assets, physics, audio, events, and
a complete worked example. It ends with a section on what a high-quality forest still
needs (grass, lighting, etc.).

> Existing reference docs: `docs/USER.md` (API reference) and `docs/DESIGN.md`
> (architecture). This guide is task-oriented: "how do I make a game?"

---

## 1. Project setup

ComponEng is a CMake project. Most third-party dependencies are vendored under
`include/third_party` and `src/third_party`. System dependencies are GLFW 3.3,
OpenGL, glslang, and Vulkan 1.3 for the default backend
(`-DRENDERER_BACKEND=opengl` skips Vulkan); GLM is test-only.

```bash
git clone <repository-url>
cd ComponEng
make build          # builds ComponEng, ComponEd, Demo, Editor and tests
./build/example/Demo
```

Controls: WASD to move, Space to move up, Left Shift to move down, Left Ctrl to
sprint, mouse to look. Close the window to quit.

The editor starts with a normal cursor:

```bash
./build/example/Editor
```

Controls: hold right mouse to look, WASD to fly, Space up, Left Ctrl down,
Shift to move faster, mouse wheel to zoom (dolly), Escape while looking to
release the cursor. It is a standalone editor app with no game plugins and no
scene saving yet.

To make your own game, create a new executable target (or add to the example
folder) that links against `ComponEng` and includes the engine headers:

```cmake
add_executable(MyGame src/main.cpp src/my_systems.cpp)
target_include_directories(MyGame PRIVATE include)
target_link_libraries(MyGame PRIVATE ComponEng)
```

---

## 2. The game entry point (a plugin)

Your game is a plugin: a class inheriting from `componeng::core::IPlugin`. The
engine is built from plugins (window, input, physics, camera, audio, rendering;
`DefaultPlugins` adds them all) and you add yours on top.

```cpp
#include "componeng/core/default_plugins.hpp"
#include "componeng/core/engine.hpp"

class MyGame : public componeng::core::IPlugin {
public:
    // When added: register components, systems and resources.
    void build(componeng::core::Engine& engine) override {
        // 1. Register custom components
        // 2. Register custom systems
        // 3. Set resources
    }

    // Before the first frame, once every plugin is ready (window open,
    // built-in assets loaded): create the starting state.
    void ready(componeng::ecs::World& world) override {
        // 4. Create entities + add components
        // 5. Load assets (shaders, textures, meshes, materials)
    }

    // After systems are destroyed, before the window closes.
    void cleanup(componeng::ecs::World& world) override {
        // Optional: save scene, write telemetry, etc.
    }
};

int main() {
    componeng::core::Engine engine;
    engine.add(componeng::core::DefaultPlugins{}).add(MyGame{}).run();
    return 0;
}
```

`Engine::run()` does: every plugin's `ready()` in the order added →
`world.createSystems()` → the runner (the window's main loop: system updates,
ImGui, swap buffers) → `world.destroySystems()` → every plugin's `cleanup()` in
reverse order. A plugin's `build()` runs as soon as it is added.

Plugins are also how features are packaged. `plugins.disable<audio::AudioPlugin>()`
drops one from the defaults, `engine.require<OtherPlugin>()` inside `build()`
declares a dependency. Headless means omitting both `WindowPlugin` and
`RenderPlugin`; leaving `RenderPlugin` on supplies a default `WindowPlugin`.
See the User Guide's Plugins section.

---

## 3. Creating components

Components are plain data structs. Put them in a header, register them in your plugin's `build()`,
and add them to entities.

### Define a component

```cpp
#pragma once
#include "componeng/core/types.hpp"

namespace mygame {

struct HealthComponent {
    float current = 100.0f;
    float max     = 100.0f;
    bool  invulnerable = false;
};

struct VelocityComponent {
    componeng::core::Vec3 linear  = {0,0,0};
    componeng::core::Vec3 angular = {0,0,0};
};

} // namespace mygame
```

### Register components

Built-in components (Transform, Mesh, Material, Color, DirectionalLight, Skybox,
LOD, ProceduralInstances, Camera, RigidBody, Collider and Audio) are registered by
their plugins automatically. `PointLightComponent` exists but is not registered or
used by the renderer. Register your own in `build()`:

```cpp
world.registerComponents<
    mygame::HealthComponent,
    mygame::VelocityComponent
>();
```

> Limit: `MAX_COMPONENTS = 64` distinct component types, `MAX_ENTITIES = 100000`,
> `MAX_ARCHETYPES = 256`. Keep this in mind for large worlds.

### Add components to an entity

```cpp
ecs::EntityID player = world.createEntity();

world.addComponents(player,
    componeng::core::TransformComponent{
        .position = {0.0f, 2.0f, 0.0f},
        .rotation = {0.0f, 0.0f, 0.0f},
        .scale    = {1.0f, 1.0f, 1.0f}
    },
    mygame::HealthComponent{100.0f, 100.0f},
    mygame::VelocityComponent{{5.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}}
);
```

Adding multiple components in one `addComponents` call is more efficient because the
entity moves to its final archetype in a single step.

### Access components

```cpp
auto& health = world.getComponent<mygame::HealthComponent>(player);
if (world.hasComponent<mygame::VelocityComponent>(player)) {
    auto& vel = world.getComponent<mygame::VelocityComponent>(player);
}
world.removeComponent<mygame::HealthComponent>(player);
```

Removing a component moves the entity to a different archetype (swap-remove, O(1)).

---

## 4. Creating systems

Systems contain game logic and run on entities matching a query. Inherit from
`componeng::ecs::ISystem`.

```cpp
#pragma once
#include "componeng/ecs/system.hpp"

class HealthSystem : public componeng::ecs::ISystem {
public:
    void onUpdate(const componeng::ecs::SystemState& state) override;
};
```

```cpp
#include "health_system.hpp"
#include "my_components.hpp"
#include "componeng/ecs/world.hpp"

void HealthSystem::onUpdate(const componeng::ecs::SystemState& state) {
    state.world->query().with<mygame::HealthComponent>().each(
        [](auto item) {
            componeng::ecs::modify<mygame::HealthComponent>(
                item, [](auto& health) {
                    if (health.current <= 0.0f) health.current = 0.0f;
                });
        }
    );
}
```

### System lifecycle

| Method | When |
|--------|------|
| `onCreate` | Once, before the first frame |
| `onUpdate` | Every frame |
| `onDestroy` | Once, during shutdown |

### System groups & execution order

Systems run in four groups, in this order:

| Group | Typical systems |
|-------|-----------------|
| `PreUpdate` | Input processing, networking |
| `Simulation` | Physics, AI, gameplay logic, editor tools |
| `Presentation` | Culling, batching, rendering |
| `FrameEnd` | Rolling the frame over (input buffers) |

Register with a group:

```cpp
world.registerSystem<mygame::HealthSystem>(componeng::ecs::SystemGroup::Simulation);
```

You can also declare ordering inside a group, so one system runs after (or before)
another:

```cpp
world.addSystemDependencies<renderer::BatchingSystem, renderer::CullingSystem>(); // after
world.addSystemBefore<MySystem, camera::CameraSystem>();                          // before
```

They are resolved when the systems are created, so order of declaration does not
matter, and an unknown system, a reference to a later group or a cycle throws.

### SystemState

```cpp
float dt = state.deltaTime;           // seconds since last frame
ecs::World* world = state.world;      // queries, resources, events
double time = state.world->getTime(); // total elapsed time
```

---

## 5. Using queries

Queries iterate entities that have a specific set of components. They're the
primary way systems find their data. Declare the set with `with<Ts...>()`, then
choose access on the proxy item: `get<T>()` returns `const T&`, while
`set<T>(value)` and `modify<T>(fn)` write and bump that entity's row version.
Mutability is no longer part of the declaration.

```cpp
// All entities with a Transform, read-only
world.query().with<componeng::core::TransformComponent>().each(
    [](auto item) {
        const auto& t = componeng::ecs::get<componeng::core::TransformComponent>(item);
        /* ... */
    }
);

// Entities with Transform (read) AND Mesh (modified)
world.query()
    .with<componeng::core::TransformComponent,
          componeng::renderer::MeshComponent>()
    .each([](auto item) {
        const auto& transform =
            componeng::ecs::get<componeng::core::TransformComponent>(item);
        componeng::ecs::modify<componeng::renderer::MeshComponent>(
            item, [&transform](auto& mesh) {
                /* ... */
            });
    });

// With entity ID; apply structural changes after iteration
std::vector<ecs::EntityID> dead;
world.query().with<componeng::core::TransformComponent>()
    .eachWithEntity([&dead](ecs::EntityID e, auto item) {
        if (shouldDie(e)) dead.push_back(e);
    });
for (auto e : dead) world.destroyEntity(e);

// Exclude entities with a component
world.query().with<componeng::core::TransformComponent>()
    .exclude<componeng::physics::ColliderComponent>()
    .each([](auto item) {
        componeng::ecs::modify<componeng::core::TransformComponent>(
            item, [](auto& transform) {
                /* ... */
            });
    });

// Parallel over the thread pool
world.query().with<mygame::HealthComponent>()
    .eachParallel(state.world->threadPool(),
        [](auto item) {
            componeng::ecs::modify<mygame::HealthComponent>(
                item, [](auto& h) {
                    /* ... */
                });
        });
```

A component may be declared only once per query. Take write access only in the
branches that write: unchanged rows keep their versions, so caches do less work.
The mutable reference passed to `modify` is scoped to the callback; to replace a
whole component in one step, use `set<T>(item, value)` instead. Outside queries,
`world.getComponent<T>(e)` is a mutable (write) access and
`world.readComponent<T>(e)` is the read-only one.

> `eachParallel` gives tasks disjoint rows, so per-row version bumps are safe.
> The coarse column version is bumped once on the calling thread after all
> tasks finish. Avoid touching components that other systems read simultaneously.

---

## 6. Working with resources

Resources are singletons shared across systems, stored in the World by type.

### Built-in resources

| Resource | Purpose |
|----------|---------|
| `input::InputState` | Raw keyboard / mouse state |
| `input::ActionState` | Mapped actions (MoveForward, Jump, Sprint...) |
| `camera::MainCamera` | Entity ID of the active camera |
| `renderer::AssetManager` | Loaded shaders, textures, meshes, materials |
| `audio::AudioManager` | Sound playback |
| `resources::Fog` | Fog colour and distances passed to shaders |
| `resources::RenderSettings` | Depth pre-pass, LOD fade, FXAA, render scale |
| `renderer::rhi::IDevice` | GPU backend (Vulkan or OpenGL 4.6) |

### Accessing resources

```cpp
auto& input  = state.world->getResource<componeng::input::InputState>();
auto& actions= state.world->getResource<componeng::input::ActionState>();
auto& cam    = state.world->getResource<componeng::camera::MainCamera>();

if (actions.down(componeng::input::Action::MoveForward)) { /* ... */ }
float mx = input.getMouseDeltaX();
float my = input.getMouseDeltaY();
```

### Setting resources

```cpp
ecs::EntityID camera = world.createEntity();
world.addComponents(camera,
    componeng::core::TransformComponent{},
    camera::CameraComponent{.fov = 45.0f, .aspectRatio = 16.0f/9.0f,
                            .nearPlane = 0.1f, .farPlane = 10000.0f});
world.setResource(componeng::camera::MainCamera{.entity = camera});
```

Or set a custom resource:

```cpp
struct GameSettings { float volume = 0.8f; };
world.setResource(GameSettings{});
auto& settings = world.getResource<GameSettings>();
```

---

## 7. Working with assets

`renderer::AssetManager` loads shaders, textures, meshes, and materials and caches
them by name. It is a World resource; `RenderPlugin` creates it in `ready()`.

Load assets in `ready()`. Resolve paths with `utils::Utils::getAssetPath` so they
work from any build directory:

```cpp
#include "componeng/utils/utils.hpp"

using namespace componeng;

auto &assets = world.getResource<renderer::AssetManager>();

assets.loadShader(
    utils::Utils::getAssetPath("assets/shaders/forest.vert").c_str(),
    utils::Utils::getAssetPath("assets/shaders/forest.frag").c_str(),
    nullptr, "forest");
assets.loadTexture(
    utils::Utils::getAssetPath("assets/textures/grass.png").c_str(), true,
    "grass");
assets.loadMesh(
    utils::Utils::getAssetPath("assets/models/tree.obj").c_str(), "tree");

// Register a material (shader + texture pair)
assets.registerMaterial<renderer::DiffuseMaterial>("grass_mat", "forest",
                                                   "grass");
```

Access by ID:

```cpp
auto &assets = world.getResource<renderer::AssetManager>();
componeng::core::HandleID meshID   = assets.getMeshID("tree");
componeng::core::HandleID texID    = assets.getTextureID("grass");
componeng::core::HandleID shaderID = assets.getShaderID("forest");
componeng::core::HandleID matID    = assets.getMaterialID("grass_mat");
```

### Materials

`MaterialComponent.materialName` refers to a registered material name. At render
time the engine resolves it to a shader + texture + vertex layout.

`DiffuseMaterial` (built-in) writes per-instance data: `instanceModel` (mat4) and
`instanceColor` (vec4). The diffuse shader reads:

- `viewProj`, `lightDir` and `lightColor` from the `FrameData` block
- `layout(location = 3) in mat4 instanceModel`
- `layout(location = 7) in vec4 instanceColor`
- `layout(BIND(1, 1)) uniform sampler2D albedoMap`

#### Writing a shader

Shaders are `#version 460` GLSL, compiled to SPIR-V when they load, and the same
source runs on both backends. A few rules come with that:

- Give every vertex input, vertex output and fragment output an explicit
  `layout(location = N)`.
- Give every uniform block, storage block and sampler an explicit
  `layout(BIND(set, binding))`. Set 0 is the engine's per-frame block, set 1 is
  the shader's own, with at most 8 bindings each and no binding number used
  twice in a set. `BIND` is predefined; do not write `set = N` yourself.
- There are **no loose uniforms**. Put parameters in a uniform block (see
  below), textures in `sampler2D`s and long lists in storage blocks.
- Use `VERTEX_INDEX` and `INSTANCE_INDEX` instead of `gl_VertexID` / `gl_InstanceID`
  (or the Vulkan `*Index` names); `INSTANCE_INDEX` counts from 0 within the draw.
- `#include "name.glsl"` pulls in a file found next to the including file, or in
  the engine's `assets/shaders` (`frame_data.glsl`, `mesh_instance.glsl`,
  `lod_fade.glsl` are there). A file is included once. Errors name the real file.
- Clip space is `y` up with depth in [0, 1]. `core::perspective` and
  `FrameData::viewProj` already follow this; if a shader builds its own
  projection, use `core::perspective`.

A shader that fails to compile is logged with the compiler's messages, and
materials that use it draw nothing.

#### Material parameters, textures and buffers

A shader's own parameters live in one uniform block at set 1, binding 0. A
material sets them by member name; the type must match exactly (a `float` member
takes a `float`, an `int` an `int`, and so on), and an unknown name or a wrong
type is logged once and ignored:

```glsl
layout(std140, BIND(1, 0)) uniform Material {
    float windStrength;
    vec3 tint;
};
layout(BIND(1, 1)) uniform sampler2D albedoMap;
```

```cpp
material.setUniform("windStrength", 0.4f);
material.setUniform("tint", core::Vec3(1.0f, 0.9f, 0.8f));
```

Textures are named samplers (`albedoMap` is the material's own texture;
`setTexture("heightMap", id)` fills any other), and `setUniformBuffer` /
`setStorageBuffer` bind a buffer to a block by its name. A sampler or block the
material gives nothing for is logged once and reads white or zeros.

Write a custom `IMaterial` subclass to add more per-instance attributes
(e.g., wind speed for grass, normal maps, PBR parameters). Override
`writeInstanceData`, which runs once per rendered entity per frame and writes
straight into the batch's instance buffer:

```cpp
class GrassMaterial : public renderer::IMaterial {
public:
  using IMaterial::IMaterial;

  // Called when the material receives its vertex layout. Look the shader's
  // attributes up here, once, not per entity.
  void resolveInstanceSlots(const renderer::api::VertexLayout &layout) override {
    m_position = renderer::findInstanceSlot(layout, m_positionName);
    m_wind = renderer::findInstanceSlot(layout, m_windName);
  }

  void writeInstanceData(const renderer::InstanceContext &ctx,
                         renderer::InstanceWriter &out) const override {
    const auto &grass = ctx.world.getComponent<GrassComponent>(ctx.entity);
    out.set(m_position, grass.position);   // matches `in vec3 instancePosition`
    out.set(m_wind, grass.windStrength);   // matches `in float instanceWind`
  }

private:
  const core::Name m_positionName{"instancePosition"};
  const core::Name m_windName{"instanceWind"};
  renderer::InstanceSlot m_position;
  renderer::InstanceSlot m_wind;
};
```

Use `findInstanceMatrixSlot` for a `mat4` attribute. A slot is just the
attribute's offset and width, so writing through one is a plain copy; writing by
`Name` (`out.set(core::Name("instancePosition"), ...)`) still works but searches
the layout on every call, which adds up over thousands of entities.

`InstanceContext` carries the world, the entity, its `TransformComponent` and a
cached `modelMatrix()`. Attribute names must match the shader's instance
attributes; an attribute the shader does not declare gives an invalid slot, and
writing to one does nothing. `writeInstanceData` is the only per-instance hook
a material has, and every material must override it.

#### Per-frame values in custom shaders

Camera, light, fog and time are uploaded once per frame to a uniform buffer.
A shader opts in with one line, which declares this block at set 0 (the same in
every stage) so the members are used by bare name:

```glsl
#include "frame_data.glsl"
// layout(std140, BIND(0, 0)) uniform FrameData {
//     mat4 viewProj;
//     vec3 cameraPos;      float time;
//     vec3 lightDir;       float fogDensity;   // DirectionalLightComponent
//     vec3 lightColor;     float fogStart;
//     vec3 ambientColor;   float ambientStrength;
//     vec4 fogColor;
//     float fogEnd;
// };
```

The layout must match `renderer/frame_data.hpp`; the engine logs an error at
shader load if the sizes disagree. A shader that needs no per-frame values can
leave the include out.

#### Material type and render state

Each material has a `MaterialType` that decides which pass draws it:

- `Opaque` (the default): drawn first. When the depth pre-pass is enabled, each
  pixel runs the fragment shader once. The renderer sets blending and depth for
  these itself; the material's `RenderState` only contributes its culling mode.
  The fragment shader must not `discard`, because the pre-pass cannot see it.
- `Cutout`: opaque, but the fragment shader may `discard` (alpha-tested leaves,
  fences, billboards). Drawn with the opaque batches in the same state. In the
  pre-pass it runs its own fragment shader, so the holes are cut into depth too
  (see below).
- `Transparent`: drawn after the opaque geometry and the sky, with the
  material's `RenderState` applied as given. Use it for anything blended, and
  for overlays that ignore depth (`depthTest = false`).

```cpp
auto &glass = assetManager.getMaterial(assetManager.getMaterialID("glass"));
glass.setType(renderer::MaterialType::Transparent);
```

The depth pre-pass is off by default. When enabled, it runs each opaque shader's
vertex stage again with an empty fragment shader, so a vertex shader used by an
opaque material must declare `invariant gl_Position;` (the bundled shaders do)
to get bit-identical depth in both passes; without it you may see speckled gaps.
Turn it on with `world.getResource<resources::RenderSettings>().depthPrepass = true`.

A `Cutout` material's fragment shader is compiled a second time with
`COMPONENG_DEPTH_PREPASS` defined, for the pre-pass, so there is one copy of the
alpha test. Return right after the `discard` when the macro is set, so the
pre-pass skips the lighting; without that it is still correct, only slower:

```glsl
if (tex.a < cutoff) discard;
#ifdef COMPONENG_DEPTH_PREPASS
return;
#endif
```

The pre-pass binds the same material set as the colour pass, so the alpha test
can read any of the material's textures. Whether
the pre-pass pays off depends on the scene: it repeats the vertex stage of every
opaque and cutout draw, so a vertex-heavy scene can lose more than it saves.

Each material also carries a `RenderState`. For opaque and cutout draws the
renderer sets depth and blending itself; the material contributes its culling
mode. Transparent draws use the material state as given. The material default is
back-face culling, depth test and write, and alpha blending.

```cpp
renderer::api::RenderState state;
state.cull = renderer::api::CullMode::None;     // double-sided
state.blend = renderer::api::BlendMode::None;   // opaque, no blending cost
assetManager.getMaterial(assetManager.getMaterialID("leaf")).setRenderState(state);
```

#### Texture options

`loadTexture` takes an optional `TextureDesc`. The defaults are the engine's
original behaviour (clamped, trilinear, linear colour), so existing code is
unchanged.

```cpp
renderer::api::TextureDesc desc;
desc.wrap = renderer::api::TextureWrap::Repeat;   // tile instead of clamping
desc.anisotropy = 8.0f;                           // sharper at grazing angles
assets.loadTexture(
    componeng::utils::Utils::getAssetPath("assets/textures/white.png").c_str(),
    /*alpha=*/false, "ground", desc);
```

| Field | Values | Notes |
|---|---|---|
| `wrap` | `ClampToEdge` (default), `Repeat`, `MirroredRepeat` | applies to both axes |
| `minFilter`, `magFilter` | `Linear` (default), `Nearest` | `Nearest` gives crisp pixels |
| `mipmaps` | `true` (default) | with `false`, minification does not blend levels |
| `anisotropy` | `1` = off (default) | clamped to the GPU's limit, ignored if unsupported |
| `srgb` | `false` (default) | see below |

Set `srgb = true` only for colour images that a shader reads and then lights in
linear space and encodes itself, as `pbr.frag` does. Normal, roughness, metallic
and AO maps are data and stay linear. With a shader that uses the sampled value
directly as the output colour (the diffuse shader), an sRGB texture comes out
too dark. A file that cannot be read becomes a 1x1 magenta texture and an error
is logged.

#### Culling

`CullingSystem` tests every renderable entity's bounding box (the mesh's own
bounds under its transform) against the camera frustum, whether or not it has a
physics collider, and sets `MeshComponent::culled`. Culled entities are skipped
before any instance data is written. `MeshComponent::visible` is yours: the
engine never changes it, so hiding an entity and culling one are independent.

An entity's ids are resolved during its first frame, so it is drawn
unconditionally that frame and culled from the next.

If a vertex shader moves geometry outside the mesh's own bounds (billboards,
wind sway, waves), widen the box so such entities are not culled while still
partly on screen:

```cpp
material.setBoundsPadding(2.0f);   // metres, on every side
```

#### Anti-aliasing

Edges are smoothed with FXAA, on by default. The scene is drawn into an
off-screen target the size of the window's viewport and then copied to the
window through the `post_process` shader (`assets/shaders/post_process.*`, loaded by the render
plugin). It works the same on OpenGL and Vulkan, costs one extra full-screen
pass, and also softens edges multisampling would miss, such as alpha-tested
leaves. The debug UI is drawn afterwards, so it stays sharp.

```cpp
auto &settings = world.getResource<resources::RenderSettings>();
settings.antiAliasing = resources::AntiAliasing::None;  // draw straight to the window
```

It can be changed while the game runs, from code or from the debug UI's
"Render Options" tab, which also switches the depth pre-pass and LOD dithering.

`settings.renderScale` (default 1, range 0.25 to 2) draws the scene at that
fraction of the window's size and scales it to fit: below 1 trades sharpness
for speed, above 1 supersamples (2 averages 2x2 pixels per window pixel, at
four times the fragment cost). It uses the same off-screen target and shader as
FXAA, with or without FXAA on top, and has a slider in the Render Options tab.

#### The sky

Add a `SkyboxComponent` to any entity. The first one found is drawn behind
everything as a full-screen triangle; it needs no mesh.

```cpp
ecs::EntityID sky = world.createEntity();
world.addComponents(sky, renderer::SkyboxComponent{
    .color = core::Vec3(0.25f, 0.5f, 0.9f),  // overhead
    .horizonFromFog = true});                // horizon follows the fog colour
```

| Field | Default | Meaning |
|---|---|---|
| `shaderName` | `"skybox"` | shader to draw the sky with |
| `color` | (0.5, 0.7, 1.0) | colour straight overhead (`skyColor` in the shader) |
| `horizonColor` | (0.7, 0.8, 0.95) | horizon colour, used when `horizonFromFog` is false |
| `horizonFromFog` | `true` | use the `Fog` colour at the horizon so fogged ground fades into the sky |

A custom sky shader is loaded like any other (`loadShader`, then set
`shaderName`). Its contract:

- The vertex shader gets no vertex data and derives its three positions from
  `VERTEX_INDEX`. Copy `assets/shaders/skybox_procedural.vert` and change only
  what you need; keep `gl_Position = vec4(ndc, 1.0, 1.0)` so the sky sits at the
  far plane.
- Its material block (set 1, binding 0) holds the parameters the engine sets
  every frame, by these names: `mat4 invSkyViewProj` (inverse of projection
  times rotation-only view; unprojecting a pixel gives its view direction),
  `vec3 skyColor`, `vec3 horizonColor`. A member it does not declare is skipped.
- Per-frame values (`lightDir`, `lightColor`, fog, camera, time) come from the
  `FrameData` block, which the shader declares.
- Drawn with culling off, depth test `<=`, and depth writes off.

### Attaching assets to an entity

```cpp
ecs::EntityID tree = world.createEntity();
world.addComponents(tree,
    componeng::core::TransformComponent{
        .position = {10.0f, 0.0f, -5.0f},
        .scale    = {2.0f, 2.0f, 2.0f}
    },
    componeng::renderer::MeshComponent{
        .meshName = "tree",   // resolved to meshID at runtime
        .visible  = true
    },
    componeng::renderer::MaterialComponent{
        .materialName = "grass_mat"
    },
    componeng::renderer::ColorComponent{
        .color = {1.0f, 1.0f, 1.0f, 1.0f}
    }
);
```

Note: `MeshComponent.meshName` and `MaterialComponent.materialName` are serialized
names; the engine resolves them to `meshID`/`materialID` handles. You can also set
the handles directly if you load assets yourself.

---

## 8. Physics

The `PhysicsSystem` runs in the Simulation group at a fixed 60 Hz timestep with an
accumulator. It does gravity integration, sweep-and-prune broad-phase, narrow-phase
(AABB/AABB, sphere/sphere, AABB/sphere), and impulse-based collision response.

Make an entity physical:

```cpp
world.addComponents(entity,
    componeng::core::TransformComponent{.position = {0, 10, 0}},
    componeng::physics::RigidBodyComponent{
        .type = componeng::physics::RigidBodyComponent::Type::Dynamic,
        .mass = 1.0f,
        .restitution = 0.5f
    },
    componeng::physics::ColliderComponent{
        .type = componeng::physics::ColliderType::Box,
        .transform = componeng::core::TransformComponent{}
    }
);
```

RigidBody types: `RigidBodyComponent::Type::{Static, Dynamic, Kinematic}`.
Collider types: `ColliderType::{Box, Sphere}`.

Collision events are emitted via the event bus (`collision_event.hpp`); systems can
read them with `world.getEvents<componeng::events::CollisionEvent>()`.

---

## 9. Audio

Audio uses miniaudio. The `AudioManager` is a resource: register a sound file once
under a name, then play it through an `AudioComponent` or directly.

```cpp
auto& audio = world.getResource<componeng::audio::AudioManager>();
audio.registerSound(
    componeng::utils::Utils::getAssetPath("assets/audio/boop.wav").c_str(),
    "boop");
// Long files (music, ambience) can stream from disk instead of living in memory:
audio.registerSound(
    componeng::utils::Utils::getAssetPath("assets/audio/wind.mp3").c_str(),
    "wind", /*stream=*/true);

ecs::EntityID snd = world.createEntity();
world.addComponents(snd,
    componeng::core::TransformComponent{.position = {0,0,0}},
    componeng::audio::AudioComponent{
        .audioName = "boop",
        .loop = true,
        .is3D = true,
        .minDistance = 1.0f,
        .maxDistance = 100.0f
    }
);
```

`AudioComponent` is driven by its `play` flag. `playOnAwake` (default true) sets it when
the sound is created; after that, set `play = true` to start or resume and `false` to
pause. `isPlaying` reports what is audible. A sound that is not looping clears `play`
when it ends. Volume, pitch and loop are re-read every frame, so they can be changed
live. With `is3D = false` the sound ignores the listener (music, ambience); with
`is3D = true` it is positioned from the entity's transform.

For one-shots, skip the component:

```cpp
audio.playOneShot("boop", /*volume=*/0.8f);                   // not positioned
audio.playOneShotAt("boop", x, y, z, 0.8f, 1.0f, 1.0f, 50.0f); // at a point
```

Lower level: `createSound(name, spatialized, autoRelease)` returns a handle and
`getSound(id)` the `Sound` to configure; instances made with `autoRelease` (the default)
are reclaimed once they have played to the end, others live until `releaseSound(id)`.
`setMasterVolume()` scales everything.

---

## 10. Events

The double-buffered event bus decouples systems.

```cpp
struct DamageEvent {
    ecs::EntityID target;
    ecs::EntityID attacker;
    float amount;
};

// Emit
state.world->emitEvent<mygame::DamageEvent>({target, attacker, 10.0f});

// Receive (next frame's read buffer)
const auto& events = state.world->getEvents<mygame::DamageEvent>();
for (const auto& e : events) {
    auto& hp = state.world->getComponent<mygame::HealthComponent>(e.target);
    hp.current -= e.amount;
}
```

---

## 11. Complete example: a small scene

This puts it all together — a camera, a ground plane, some crates, and a player
controller.

```cpp
// main.cpp
#include "componeng/core/default_plugins.hpp"
#include "componeng/core/engine.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/camera/camera_component.hpp"
#include "componeng/renderer/component/mesh_component.hpp"
#include "componeng/renderer/component/material_component.hpp"
#include "componeng/renderer/asset_manager.hpp"
#include "componeng/utils/utils.hpp"
#include "componeng/physics/rigidbody_component.hpp"
#include "componeng/physics/collider_component.hpp"
#include "componeng/camera/main_camera.hpp"
#include "player_controller.hpp"

using namespace componeng;

class Game : public core::IPlugin {
public:
    void build(core::Engine& engine) override {
        engine.world().registerSystem<PlayerController>(ecs::SystemGroup::Simulation);
    }

    void ready(ecs::World& world) override {
        using namespace componeng::renderer;
        using namespace componeng::physics;

        // Load assets
        auto &assets = world.getResource<renderer::AssetManager>();
        assets.loadShader(
            utils::Utils::getAssetPath("assets/shaders/diffuse.vert").c_str(),
            utils::Utils::getAssetPath("assets/shaders/diffuse.frag").c_str(),
            nullptr, "game_diffuse");
        assets.loadTexture(
            utils::Utils::getAssetPath("assets/textures/white.png").c_str(),
            false, "game_white");
        assets.registerMaterial<DiffuseMaterial>("game_diffuse_mat",
                                                 "game_diffuse", "game_white");
        assets.loadMesh(
            utils::Utils::getAssetPath("assets/models/cube.obj").c_str(),
            "game_cube");

        // Main camera
        ecs::EntityID cam = world.createEntity();
        world.addComponents(cam,
            core::TransformComponent{.position = {0, 5, 10}, .rotation = {0,0,0}},
            camera::CameraComponent{.fov = 45.0f, .aspectRatio = 16.0f/9.0f,
                                    .nearPlane = 0.1f, .farPlane = 10000.0f});
        world.setResource(camera::MainCamera{.entity = cam});

        // Ground
        ecs::EntityID ground = world.createEntity();
        world.addComponents(ground,
            core::TransformComponent{.position = {0,-1,0}, .scale = {20,1,20}},
            MeshComponent{.meshName = "game_cube", .visible = true},
            MaterialComponent{.materialName = "game_diffuse_mat"},
            ColorComponent{.color = {0.4f, 0.6f, 0.4f, 1.0f}},
            RigidBodyComponent{.type = RigidBodyComponent::Type::Static},
            ColliderComponent{.type = ColliderType::Box});

        // 50 crates
        for (int i = 0; i < 50; ++i) {
            ecs::EntityID crate = world.createEntity();
            float x = (i % 10) * 2.5f - 12.5f;
            float z = (i / 10) * 2.5f - 12.5f;
            world.addComponents(crate,
                core::TransformComponent{.position = {x, 2, z}, .scale = {1,1,1}},
                MeshComponent{.meshName = "game_cube", .visible = true},
                MaterialComponent{.materialName = "game_diffuse_mat"},
                ColorComponent{.color = {0.8f, 0.5f, 0.3f, 1.0f}},
                RigidBodyComponent{.type = RigidBodyComponent::Type::Dynamic,
                                   .mass = 1.0f, .restitution = 0.4f},
                ColliderComponent{.type = ColliderType::Box});
        }

    }
};

int main() {
    core::Engine engine;
    engine.add(core::DefaultPlugins{}).add(Game{}).run();
    return 0;
}
```

The `PlayerController` system (from the example) reads `InputState`/`ActionState`
and `MainCamera`, then moves the camera transform with WASD + mouse.

---

## 12. Scene serialization

Scenes can be saved to / loaded from JSON:

```cpp
#include "componeng/serialization/scene_serializer.hpp"
#include "componeng/utils/utils.hpp"

auto path = componeng::utils::Utils::getAssetPath("assets/scenes/my_scene.json");
componeng::serialization::SceneSerializer::save(world, path);
componeng::serialization::SceneSerializer::load(world, path);
```

Components are serialized via the `SERIALIZABLE_COMPONENT` macro and a field list
(see `transform_component.hpp` for the pattern). Runtime-only handles
(`meshID`, `materialID`, etc.) are not serialized — only the name fields are.

---

## 13. High-quality forest scene: what's needed

The engine already covers instancing, culling, LOD, fog, sky and PBR. A
"super high quality forest" still needs terrain, billboard/impostor grass,
shadows and tuned assets. Below is what exists and what is missing.

### A. Geometry & instancing (what the engine already supports well)

A forest is fundamentally an instancing problem: thousands of trees + millions of
grass blades, mostly identical meshes at different positions/scales.

| Feature | Engine status | Notes |
|---------|---------------|-------|
| GPU instancing | ✅ Supported | `RenderSystem` batches by (mesh, material) and draws instanced |
| Dynamic batching | ✅ Supported | `BatchingSystem` groups visible entities per draw key |
| Frustum culling | ✅ Supported | `CullingSystem` rejects entities outside the view frustum |
| Per-instance model + color | ✅ Supported | `DiffuseMaterial` writes `instanceModel` + `instanceColor` |
| LOD (levels of detail) | ✅ Supported | `LodComponent` + `LodSystem` pick by distance or screen height |
| Billboard / impostor grass | ❌ Not built in | Add camera-facing quads and a distance falloff |

**What to add for a forest:**
- A `GrassComponent` for wind parameters and per-instance position/scale/color.
- Camera-facing grass quads with a distance fade, using instancing and the existing
  LOD hooks where useful.
- Distant tree impostors/billboards.

### B. Lighting (needs the most work)

Current lighting: `FrameUniforms` feeds one directional light plus ambient and fog
to every shader from `FrameData`. `pbr.frag` uses them with Cook-Torrance PBR;
`diffuse.frag` still uses a hardcoded 0.1 ambient term. Point lights, shadows and
IBL are not consumed by the renderer.

| Feature | Engine status | What's needed |
|---------|---------------|---------------|
| Directional light (sun/moon) | ✅ Supported | `DirectionalLightComponent` feeds one `FrameData` light; only one sun at a time |
| Point lights | ❌ Not used by renderer | `PointLightComponent` exists but nothing consumes it |
| Shadows (shadow maps) | ❌ Not present | Need depth-pass rendering + shadow-map samplers in shaders |
| Ambient light / environment | ⚠️ Partial | `FrameData` has `ambientColor`/`ambientStrength`; PBR uses them, diffuse hardcodes 0.1; no IBL |
| Fog | ✅ Supported | `resources::Fog` feeds `FrameData`; `pbr.frag` fades by start/end |
| Normal maps / PBR | ✅ Supported | `PbrMaterial` + `pbr.frag` provide Cook-Torrance PBR with normal/metallic/roughness/AO maps |

**Remaining work for a forest:**
1. Add shadow maps: render depth from the light, sample with PCF in `pbr.frag`.
2. Aggregate multiple lights if needed; `FrameData` carries one directional light
   and point lights are unused.
3. Add IBL/environment lighting through `ambientColor` or a dedicated resource.
4. Use the built-in procedural sky (`assets/shaders/skybox_procedural.*`) as the
   visible background; it does not yet light the scene.
5. Tune `resources::Fog` so distant trees fade into the sky.

### C. Materials & texturing

- `MaterialComponent` selects a registered material. `DiffuseMaterial` supports one
  albedo texture; `PbrMaterial` adds normal, metallic, roughness and AO maps via
  `AssetManager::registerPbrMaterial`.
- Texture arrays or atlases would let you batch many different tree/grass types in
  one draw call instead of switching textures.

### D. Terrain

The engine has no terrain system. For a forest you need:
- A heightmap-based terrain mesh (or imported `.obj` terrain)
- A `TerrainComponent` with height lookup (for placing trees/grass on the surface
  and for player collision)
- Ground texture splatting (grass/dirt/rock layers)

### E. Animation (wind)

- Grass and leaves should sway. Declare the `FrameData` block in a custom
  vertex shader (see "Per-frame values in custom shaders") and offset vertices
  by `sin(time + position)`, using the block's `time`.

### F. Performance considerations for a forest

| Technique | Why it matters |
|-----------|----------------|
| Frustum culling (already present) | Don't render trees behind the camera |
| LOD + impostors | Far trees = cheap billboards |
| Occlusion culling | Trees behind other trees/terrain |
| Instancing per (mesh, material) | Minimize draw calls |
| Thread pool for instance-data builds | `eachParallel` exists; use it for grass |
| Far plane / fog | Cuts distant geometry; fog hides the cutoff |

---

## 14. Quick reference: built-in types

```cpp
// Math
componeng::core::Vec3, Vec4, Mat4, Vec2
componeng::core::radians(deg), normalize(), cross(), dot(), lookAt(), perspective()

// Components
componeng::core::TransformComponent
componeng::renderer::MeshComponent, MaterialComponent, ColorComponent
componeng::renderer::DirectionalLightComponent, PointLightComponent
componeng::camera::CameraComponent
componeng::physics::RigidBodyComponent, ColliderComponent
componeng::audio::AudioComponent

// Resources
componeng::input::InputState, ActionState
componeng::camera::MainCamera
componeng::renderer::AssetManager (World resource)
componeng::audio::AudioManager

// Systems
componeng::ecs::ISystem, SystemState, SystemGroup::{PreUpdate,Simulation,Presentation,FrameEnd}
```

### Where to find things

```
include/componeng/
├── core/              engine.hpp, plugin.hpp, default_plugins.hpp, transform_component.hpp, types.hpp
├── ecs/               world.hpp, system.hpp, system_manager.hpp, query.hpp, thread_pool.hpp
├── input/             input_state.hpp, action_state.hpp, input_plugin.hpp, input_system.hpp
├── events/            event_bus.hpp, collision_event.hpp, entity_event.hpp
├── serialization/     scene_serializer.hpp, component_serializer.hpp
├── editor/            editor_plugin.hpp, editor_camera_system.hpp
├── window/            window.hpp, window_plugin.hpp
├── ui/                debug_ui.hpp, frame_timings.hpp
├── utils/             utils.hpp, logger.hpp
├── net/               optional networking (COMPONENG_NETWORKING=ON)
├── renderer/          asset_manager.hpp, frame_data.hpp, render_system.hpp, render_plugin.hpp
│   ├── component/     mesh_component.hpp, material_component.hpp, light_component.hpp,
│   │                  skybox_component.hpp, procedural_instances_component.hpp
│   ├── asset/         diffuse.hpp, pbr.hpp, shader.hpp, mesh.hpp, texture.hpp,
│   │                  material.hpp, parameter_block.hpp
│   ├── batching/      batching_system.hpp, draw_key.hpp, instance_data.hpp
│   ├── culling/       culling_system.hpp, bounds.hpp, frustum.hpp
│   ├── lod/           lod_component.hpp, lod_system.hpp
│   ├── pass/          depth_prepass.hpp, opaque_pass.hpp, sky_pass.hpp,
│   │                  transparent_pass.hpp, post_process_pass.hpp
│   ├── shader/        compiler.hpp, reflection.hpp, include_expander.hpp
│   └── backend/       api/, opengl/, vulkan/
├── physics/           physics_system.hpp, physics_plugin.hpp, rigidbody_component.hpp,
│                      collider_component.hpp
├── audio/             audio_system.hpp, audio_manager.hpp, audio_component.hpp
├── camera/            camera_system.hpp, camera_plugin.hpp, camera_component.hpp,
│                      main_camera.hpp
└── resources/         fog.hpp, render_settings.hpp, render_stats.hpp
```

Happy building! For a forest, start by tuning `resources::Fog`, using `PbrMaterial`
and the built-in sky, then add instanced grass/billboards and shadows.
