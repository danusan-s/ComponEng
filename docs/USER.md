# ComponEng User Guide

This guide covers what you need to know to build a game or application using ComponEng.

## Table of Contents

- [Quick Start](#quick-start)
- [Plugins](#plugins)
- [Creating Components](#creating-components)
- [Creating Systems](#creating-systems)
- [Using Queries](#using-queries)
- [Working with Resources](#working-with-resources)
- [Working with Assets](#working-with-assets)
- [Emitting and Handling Events](#emitting-and-handling-events)
- [Networking](#networking)

---

## Quick Start

1. **Create a game plugin**: a class that inherits from `IPlugin`
2. **Register your systems in `build()`**
3. **Create entities and load things in `ready()`**
4. **Add `DefaultPlugins` and your plugin to an `Engine`, then `run()`**

```cpp
#include "componeng/core/default_plugins.hpp"
#include "componeng/core/engine.hpp"

class MyGame : public componeng::core::IPlugin {
public:
    void build(componeng::core::Engine& engine) override {
        // Register systems, resources and components
        engine.world().registerSystem<MySystem>(componeng::ecs::SystemGroup::Simulation);
    }

    void ready(componeng::ecs::World& world) override {
        // Create entities, load assets
    }

    void cleanup(componeng::ecs::World& world) override {
        // Cleanup
    }
};

int main() {
    componeng::core::Engine engine;
    engine.add(componeng::core::DefaultPlugins{}).add(MyGame{}).run();
    return 0;
}
```

---

## Plugins

Everything the engine does comes from a plugin: the window and render device
(`WindowPlugin`), input, physics, the camera, audio and rendering.
`DefaultPlugins` adds all of them. Your game is a plugin too, and
so is networking if you use it. A plugin is a bundle of registrations
(components, resources, systems and the order between them). It has no per-frame
hook: per-frame work is a system the plugin registers.

```cpp
class MyGame : public componeng::core::IPlugin {
public:
    // When added: register things. Cheap; nothing is opened or loaded yet.
    void build(componeng::core::Engine& engine) override;

    // Once every plugin is built, before the first frame: create entities,
    // load assets, open sockets. Systems are created right after.
    void ready(componeng::ecs::World& world) override;

    // After the systems are destroyed, in reverse order: save state, clean up.
    void cleanup(componeng::ecs::World& world) override;
};
```

**Phases run in the order plugins were added.** `ready` of an earlier plugin runs
before a later one's, so by the time your game's `ready` runs, the window is open,
the built-in assets are loaded and the audio engine is up. `cleanup` runs in the
opposite order, so your game cleans up first.

**What to do in `build()`:**

- Register components with `engine.world().registerComponents<A, B>()`
- Register systems with `engine.world().registerSystem<MySystem>(group)`
- Add resources with `engine.world().setResource(MyResource{...})`
- Order systems with `addSystemDependencies` / `addSystemBefore` (see below)
- Declare a dependency on another plugin with `engine.require<OtherPlugin>()`

**What to do in `ready()`:**

- Create entities with `world.createEntity()`
- Add components with `world.addComponents(entity, component1, component2, ...)`
- Load assets, register sounds, load scenes

### Configuring and replacing the defaults

Plugins are plain objects, so configuration is data on them:

```cpp
componeng::core::DefaultPlugins plugins;
plugins.window.title = "My game";
plugins.disable<componeng::audio::AudioPlugin>();   // no audio at all
engine.add(plugins).add(MyGame{}).run();
```

A disabled plugin can still be added on its own, or replaced by your own.
Adding the same plugin type twice (say `AudioPlugin` while it is still part of
`DefaultPlugins`) throws and says so. `RenderPlugin` requires `WindowPlugin`; if
you disable the window it builds a default one.

### Writing a plugin for a feature

A reusable feature (networking is one) is a plugin plus its systems:

```cpp
class ScoreboardPlugin : public componeng::core::IPlugin {
public:
    int maxPlayers = 8;                       // configuration

    void build(componeng::core::Engine& engine) override {
        engine.require<componeng::net::NetPlugin>();  // built, cleaned up after, first
        engine.world().setResource(Scoreboard{maxPlayers});
        engine.world().registerSystem<ScoreboardSystem>(
            componeng::ecs::SystemGroup::Simulation);
    }
};
```

`require<P>()` adds a default `P` if there is none yet. If `P` needs constructor
arguments, add it yourself first, otherwise `require` throws.

### Running without a window

With no `WindowPlugin` the engine has no window and `run()` uses a fixed-rate loop
(60 per second) until a system calls `world.getResource<componeng::core::EngineControl>().requestExit()`.
That is what a dedicated server or a test wants. `engine.initialize()`,
`engine.update(dt)` and `engine.shutdown()` step the same thing by hand.

---

## Creating Components

Components are plain old data (POD) structs with a unique `component_name`.
They define the data associated with entities.

### Basic Component

```cpp
// file: include/my_components.hpp
#pragma once
#include "componeng/core/types.hpp"  // Provides Vec3, Mat4, etc.

namespace mygame {

struct HealthComponent {
    static constexpr const char *component_name = "HealthComponent";

    float current;
    float max;
    bool invulnerable = false;
};

struct VelocityComponent {
    static constexpr const char *component_name = "VelocityComponent";

    componeng::core::Vec3 linear;
    componeng::core::Vec3 angular;
};

} // namespace mygame
```

### Registering Components

Components must be registered before use. In your plugin's `build()`:

```cpp
void build(componeng::core::Engine& engine) override {
    // Register your custom components
    engine.world().registerComponents<
        mygame::HealthComponent,
        mygame::VelocityComponent
    >();
    
    // ... rest of init
}
```

**Note:** Built-in components (TransformComponent, MeshComponent, etc.) are registered by the built-in plugins (RenderPlugin, PhysicsPlugin, ...) when you use `DefaultPlugins`.

### Adding Components to Entities

```cpp
void ready(componeng::ecs::World& world) override {
    componeng::ecs::EntityID player = world.createEntity();
    
    // Add single component
    world.addComponent(player, mygame::HealthComponent{100.0f, 100.0f});
    
    // Add multiple components at once (more efficient)
    world.addComponents(player,
        componeng::core::TransformComponent{
            .position = {0.0f, 0.0f, 0.0f},
            .rotation = {0.0f, 0.0f, 0.0f},
            .scale = {1.0f, 1.0f, 1.0f}
        },
        mygame::HealthComponent{100.0f, 100.0f},
        mygame::VelocityComponent{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}}
    );
}
```

### Accessing Components

```cpp
// Get component (throws if entity doesn't have it)
mygame::HealthComponent& health = world.getComponent<mygame::HealthComponent>(entity);

// Check if entity has component
if (world.hasComponent<mygame::HealthComponent>(entity)) {
    // ...
}

// Remove component
world.removeComponent<mygame::HealthComponent>(entity);
```

---

## Creating Systems

Systems contain the logic that operates on entities. They inherit from `componeng::ecs::ISystem`.

### Basic System

```cpp
// file: include/my_systems.hpp
#pragma once
#include "componeng/ecs/system.hpp"

class HealthSystem : public componeng::ecs::ISystem {
public:
    void onUpdate(const componeng::ecs::SystemState& state) override;
};
```

```cpp
// file: src/my_systems.cpp
#include "my_systems.hpp"
#include "my_components.hpp"
#include "componeng/ecs/world.hpp"

void HealthSystem::onUpdate(const componeng::ecs::SystemState& state) {
    // Query all entities with HealthComponent. Declare it once with with<>();
    // modify<>() is the point where we say "this entity's data is written".
    state.world->query().with<mygame::HealthComponent>().each(
        [](auto item) {
            componeng::ecs::modify<mygame::HealthComponent>(
                item, [](auto& health) {
                    if (health.current <= 0.0f) {
                        health.current = 0.0f;
                        health.invulnerable = true;
                    }
                });
        }
    );
}
```

### System Lifecycle

Systems have three lifecycle methods:

```cpp
class MySystem : public componeng::ecs::ISystem {
public:
    // Called once when systems are created (before first frame)
    void onCreate(const componeng::ecs::SystemState& state) override {
        // Initialize system resources, cache data, etc.
    }

    // Called every frame
    void onUpdate(const componeng::ecs::SystemState& state) override {
        // Main logic here
    }

    // Called once when systems are destroyed (during shutdown)
    void onDestroy(const componeng::ecs::SystemState& state) override {
        // Cleanup
    }
};
```

### System Groups

Systems are executed in four groups in this order:

| Group | When | Common Systems |
|-------|------|----------------|
| `SystemGroup::PreUpdate` | First | Input processing, networking |
| `SystemGroup::Simulation` | Second | Physics, AI, game logic, editor tools |
| `SystemGroup::Presentation` | Third | Culling, batching, rendering |
| `SystemGroup::FrameEnd` | Last | Rolling the frame over (input buffers) |

Every group runs every frame. An app decides which behaviour it has by choosing
plugins: the editor app omits the gameplay plugins it does not want, rather than
switching groups off globally.

A system never runs before one in an earlier group. Inside a group, systems run in
registration order unless you constrain them:

```cpp
world.addSystemDependencies<MySystem, PhysicsSystem>(); // MySystem runs after PhysicsSystem
world.addSystemBefore<MySystem, CameraSystem>();        // MySystem runs before CameraSystem
```

Constraints are resolved when the systems are created, so they can be added in any
order and before the other system is registered. An unknown system, a constraint
that would put a "runs before" system in a later group than the other one, or a
cycle throws at that point instead of being ignored. Systems are destroyed in
reverse of the order they were created.

### Registering Systems

In your plugin's `build()`:

```cpp
void build(componeng::core::Engine& engine) override {
    // Register your system with a group
    engine.world().registerSystem<mygame::HealthSystem>(componeng::ecs::SystemGroup::Simulation);
    engine.world().registerSystem<mygame::DamageSystem>(componeng::ecs::SystemGroup::Simulation);
}
```

### Accessing World and DeltaTime

The `SystemState` gives you access to the world and frame timing:

```cpp
void MySystem::onUpdate(const componeng::ecs::SystemState& state) {
    // Access world for queries, resources, etc.
    componeng::ecs::World* world = state.world;
    
    // Get frame delta time in seconds
    float dt = state.deltaTime;
    
    // Use in calculations
    float velocity = 100.0f * dt;
}
```

---

## Using Queries

Queries iterate over entities that have a specific set of components. Declare
that set once with `with<Ts...>()`, then decide **per access** whether you are
reading or writing:

- `componeng::ecs::get<T>(item)` (or `get<T>(chunk, row)`) returns `const T&`
  and changes no version.
- `componeng::ecs::set<T>(item, value)` (or `set<T>(chunk, row, value)`) replaces
  the whole component and bumps that component instance's row version.
- `componeng::ecs::modify<T>(item, fn)` (or `modify<T>(chunk, row, fn)`) gives
  `fn` a `T&` only for the duration of the call and bumps the row version.

These helpers wrap the proxy member functions so generic lambdas do not need the
C++ `template` disambiguator. The member forms work too when the lambda parameter
has an explicit `QueryItem` / `QueryChunk` type. No mutable reference escapes a
`set` or `modify` call, so the version bump happens at the write site.

The row version lets a cache recompute only the entities that actually changed.
The query also bumps the coarse column version once per archetype when it
finishes, so an archetype with no writes can be skipped with one compare. Prefer
`get<>()` whenever you do not modify the data.

### Basic Query

```cpp
// Read-only: get<>() returns const T&
world.query().with<mygame::HealthComponent>().each(
    [](auto item) {
        const auto& health = componeng::ecs::get<mygame::HealthComponent>(item);
        // Inspect each entity
    }
);

// Modify fields: modify<>() scopes the T& and marks the row as changed
world.query().with<mygame::HealthComponent>().each(
    [](auto item) {
        componeng::ecs::modify<mygame::HealthComponent>(
            item, [](auto& health) { health.current += 1.0f; });
    }
);

// Replace the whole component: set<>() also marks the row as changed
world.query().with<mygame::HealthComponent>().each(
    [](auto item) {
        componeng::ecs::set<mygame::HealthComponent>(
            item, mygame::HealthComponent{100.0f, 100.0f});
    }
);
```

### Query with Multiple Components

```cpp
// Query entities with BOTH TransformComponent AND HealthComponent
world.query()
    .with<componeng::core::TransformComponent, mygame::HealthComponent>()
    .each([](auto item) {
        const auto& transform =
            componeng::ecs::get<componeng::core::TransformComponent>(item);
        componeng::ecs::modify<mygame::HealthComponent>(
            item, [&transform](auto& health) {
                // Process entities with both components
            });
    });
```

`with<>()` accepts any number of types and can be chained with `exclude<>()` in
any order. A component can only be declared once per query. Callback arguments
are a single proxy item; the order of declarations only controls which types the
query requires, not the shape of the callback. Use `get<>()` for reads, and
`set<>()` or `modify<>()` for writes.

### Query with Entity ID

If you need the entity ID (e.g., for adding/removing components):

```cpp
world.query()
    .with<componeng::core::TransformComponent, mygame::HealthComponent>()
    .eachWithEntity([](componeng::ecs::EntityID entity, auto item) {
        const auto& health =
            componeng::ecs::get<mygame::HealthComponent>(item);
        if (health.current <= 0) {
            // Can now destroy entity if needed
        }
    });
```

### Excluding Components

Exclude entities that have certain components:

```cpp
// Query all entities with TransformComponent EXCEPT those with ColliderComponent
world.query()
    .with<componeng::core::TransformComponent>()
    .exclude<componeng::physics::ColliderComponent>()
    .each([](auto item) {
        componeng::ecs::modify<componeng::core::TransformComponent>(
            item, [](auto& transform) {
                // ...
            });
    });
```

### Parallel Execution

For large numbers of entities, use `eachParallel` to distribute work across threads:

```cpp
world.query()
    .with<mygame::HealthComponent>()
    .eachParallel(state.world->threadPool(),
        [](auto item) {
            componeng::ecs::modify<mygame::HealthComponent>(
                item, [](auto& health) {
                    // Processed in parallel
                });
        });
```

`eachParallel` gives each task disjoint rows, so `set<>()` and `modify<>()` are
safe there: the row version is bumped on the worker and the coarse column version
is bumped once on the calling thread after all tasks finish. Still avoid touching
components that other systems read simultaneously.

---

## Working with Resources

Resources are singleton or shared data accessible by any system. They're stored in the World and accessed by type.

### Built-in Resources

| Resource | Purpose |
|----------|---------|
| `componeng::input::InputState` | Keyboard/mouse input state |
| `componeng::input::ActionState` | Mapped action states (WASD, etc.) |
| `componeng::camera::MainCamera` | Entity ID of the main camera |

### Accessing Resources

```cpp
void MySystem::onUpdate(const componeng::ecs::SystemState& state) {
    // Get input state
    componeng::input::InputState& input =
        state.world->getResource<componeng::input::InputState>();
    
    // Check keys
    if (input.isKeyDown(GLFW_KEY_W)) {
        // W is pressed
    }
    
    // Get mouse delta
    float mouseX = input.getMouseDeltaX();
    float mouseY = input.getMouseDeltaY();
}
```

### Using ActionState

```cpp
void MySystem::onUpdate(const componeng::ecs::SystemState& state) {
    auto& actions = state.world->getResource<componeng::input::ActionState>();
    
    // Check mapped actions
    if (actions.down(componeng::input::Action::MoveForward)) {
        // Move forward
    }
    
    if (actions.pressed(componeng::input::Action::Jump)) {
        // Jump just pressed this frame
    }
}
```

### Setting Resources

In your plugin's `build()` (or `ready()`):

```cpp
void ready(componeng::ecs::World& world) override {
    // Set the main camera entity
    componeng::ecs::EntityID camera = world.createEntity();
    world.addComponent(camera, componeng::core::TransformComponent{});
    world.addComponent(camera, componeng::camera::CameraComponent{});
    
    world.setResource(componeng::camera::MainCamera{camera});
}
```

---

## Working with Assets

`AssetManager` is a world resource (created by `RenderPlugin`) with instance
methods that load and cache shaders, textures, and meshes.

### Loading Assets

Loads are finalized on first lookup and cached. Load your assets in your plugin's
`ready()`, after `DefaultPlugins` (whose `RenderPlugin` creates the manager):

```cpp
#include "componeng/renderer/asset/diffuse.hpp"

void ready(componeng::ecs::World& world) override {
    auto& assets = world.getResource<componeng::renderer::AssetManager>();
    using componeng::utils::Utils;

    // Load shaders (vertex, fragment; no geometry shader is supported)
    assets.loadShader(
        Utils::getAssetPath("assets/shaders/my_shader.vert").c_str(),
        Utils::getAssetPath("assets/shaders/my_shader.frag").c_str(),
        nullptr,
        "my_shader"
    );
    
    // Load texture (alpha = true for RGBA, false for RGB)
    assets.loadTexture(Utils::getAssetPath("assets/textures/player.png").c_str(),
                       true, "player");
    
    // Load mesh (wavefront .obj)
    assets.loadMesh(Utils::getAssetPath("assets/models/player.obj").c_str(),
                    "player");

    // Bind the shader and texture to a material name
    assets.registerMaterial<componeng::renderer::DiffuseMaterial>(
        "player", "my_shader", "player");
}
```

### Accessing Assets

```cpp
using namespace componeng::renderer;

// Get the AssetManager from the world
auto& assetManager = world.getResource<componeng::renderer::AssetManager>();

// Get asset IDs by name
componeng::core::HandleID shaderID = assetManager.getShaderID("my_shader");
componeng::core::HandleID textureID = assetManager.getTextureID("player");
componeng::core::HandleID meshID = assetManager.getMeshID("player");

// Get const references to use
const Shader& shader = assetManager.getShader(shaderID);
const Texture2D& texture = assetManager.getTexture(textureID);
const Mesh& mesh = assetManager.getMesh(meshID);
```

### Using Assets with Components

```cpp
void ready(componeng::ecs::World& world) override {
    componeng::ecs::EntityID entity = world.createEntity();
    world.addComponents(entity,
        componeng::core::TransformComponent{
            .position = {0.0f, 0.0f, 0.0f},
            .rotation = {0.0f, 0.0f, 0.0f},
            .scale = {1.0f, 1.0f, 1.0f}
        },
        componeng::renderer::MeshComponent{.meshName = "player"},
        componeng::renderer::MaterialComponent{.materialName = "player"},
        componeng::renderer::ColorComponent{.color = {1.0f, 1.0f, 1.0f, 1.0f}}
    );
}
```

`meshName`/`materialName` are the asset names; the engine resolves
`MeshComponent::meshID` and `MaterialComponent::materialID` at runtime. A
material's texture and shader come from the registered material, not from fields
on `MaterialComponent`.

### Assets outside the engine tree

`Utils::getAssetPath("assets/...")` resolves a relative path to an absolute one.
A game that keeps its assets elsewhere registers its root once, before
`Engine::run()` (or `initialize()`); roots added this way are searched first
(newest first), then assets next to the executable, then the engine's source tree:

```cpp
componeng::utils::Utils::addAssetRoot("/path/to/mygame");   // contains assets/...
std::string shader = componeng::utils::Utils::getAssetPath("assets/shaders/my.vert");
```

### Level of detail

Give an entity a `componeng::renderer::LodComponent` next to its `MeshComponent`.
The `LodSystem` (registered by `RenderPlugin`) picks the first level whose mesh exists
and whose range covers the entity's distance to the camera, and hides it beyond
the last:

```cpp
componeng::renderer::LodComponent lod;
lod.mesh[0] = assets.getMeshID("tree_lod0");  lod.distance[0] = 40.0f;
lod.mesh[1] = assets.getMeshID("tree_lod1");  lod.distance[1] = 120.0f;
// beyond 120 m the entity is hidden
world.addComponents(e, /* transform, MeshComponent, MaterialComponent, */ std::move(lod));
```

A `mesh[k]` of 0 means "no mesh at this level", so a part can exist only up
close. Entities that form one object switch together if they share a position
and ranges.

To choose levels by how much of the screen an entity covers instead of by
metres, set `lod.size` (the object's extent in model space) and a
`screenHeight[k]` threshold per level. The entity's height on screen as a
fraction of the screen's is `size * max(|scale|) / (2 * distance * tan(fov / 2))`,
level `k` holds while it is at least `screenHeight[k]`, and a threshold of 0
never gives up:

```cpp
componeng::renderer::LodComponent lod;
lod.size = 6.0f;                                           // a 6 m tall tree
lod.mesh[0] = assets.getMeshID("tree_lod0");
lod.screenHeight[0] =
    componeng::renderer::lodScreenHeight(6.0f, 40.0f, 70.0f); // until 40 m
lod.mesh[1] = assets.getMeshID("tree_lod1");
lod.screenHeight[1] = 0.0f;                                // never hidden
```

Unlike metres, this lets big objects keep their detail further away than small
ones and follows the camera's field of view, and it does not depend on the
window's resolution. `lodScreenHeight(worldSize, distance, fov)` gives the
threshold for a switch at a distance you have in mind, with
`worldSize = size * max(|scale|)`.

#### Cross-fading between levels

By default a level change dissolves instead of popping. During the transition
the entity draws both meshes, each through a complementary screen-door (dither)
pattern, so every pixel shows exactly one of them: no blending, no sorting, one
extra instance for a fraction of a second. Two `RenderSettings` fields control
it:

```cpp
auto &settings = world.getResource<componeng::resources::RenderSettings>();
settings.lodDither = false;        // back to the hard switch
settings.lodFadeSeconds = 0.5f;    // default 0.35; 0 also means instant
```

Turning `lodDither` off mid-transition finishes every transition at once. A
level change back to the level being faded out reverses the fade where it
stands; a change to a third level mid-fade drops the old mesh at once and fades
from the level that was coming in.

The bundled `diffuse` and `pbr` shaders can fade. A shader of your own can
too, by declaring the attribute after its other per-instance ones, passing it
to the fragment stage, and discarding on it (copy `lodDither()` and the first
lines of `main` from `assets/shaders/diffuse.frag`, including the
`COMPONENG_DEPTH_PREPASS` early return, since a batch with fading instances
runs the fragment stage in the depth pre-pass so both passes discard the same
pixels). `#include "lod_fade.glsl"` gives you `lodFadeDiscard(fade)`:

```glsl
layout(location = 8) in float instanceFade;   // vertex: 0 = no fade
layout(location = 4) flat out float LodFade;   // ... LodFade = instanceFade;
// fragment: lodFadeDiscard(LodFade);
```

A material whose shader has no `instanceFade` attribute keeps the hard switch.
Entities with a `ProceduralInstancesComponent` are not faded. Note that these
shaders now contain a `discard`: with the depth pre-pass off, that can cost
early-Z on some GPUs.

### Textures and buffers from memory

Textures need not come from image files. `createTexture` takes pixels you
computed, in any `api::TextureFormat`: `R8`, `RG8`, `RGB8`, `RGBA8` (bytes),
and `R16F`, `RG16F`, `RGBA16F`, `R32F`, `RG32F`, `RGBA32F` (supplied as `float`,
stored as half or full floats). Float textures are how a shader receives real
data such as heights or densities rather than colour:

```cpp
std::vector<float> heights = bakeHeights();               // 512 x 512
componeng::renderer::api::TextureDesc desc;
desc.mipmaps = false;                                     // data, not colour
desc.minFilter = desc.magFilter =
    componeng::renderer::api::TextureFilter::Linear;
assets.createTexture("heights", 512, 512,
                     componeng::renderer::api::TextureFormat::R32F,
                     heights.data(), desc);

// Later: overwrite a region in place (rejected if it leaves the texture).
assets.updateTexture(assets.getTextureID("heights"), x, y, w, h, patch);
```

`pixels` may be `nullptr` to allocate now and fill later. `desc.srgb` only
applies to `RGB8`/`RGBA8`.

`createBuffer` / `updateBuffer` do the same for raw GPU buffers.

### Giving a material extra textures and buffers

A material can hand its shader any number of textures and buffers by name. They
are bound together with the material's own parameters as set 1 of the shader
(a name the shader does not declare is logged and ignored):

```cpp
auto &mat = assets.getMaterial(assets.getMaterialID("grass"));
mat.setUniform("windStrength", 0.4f);                              // material block member
mat.setTexture("heightMap", assets.getTextureID("heights"));       // sampler2D
mat.setUniformBuffer("Settings", assets.getBufferID("settings"));  // std140 block
mat.setStorageBuffer("Positions", assets.getBufferID("positions")); // std430 block
```

```glsl
layout(std140, BIND(1, 0)) uniform Material { float windStrength; };
layout(BIND(1, 1)) uniform sampler2D albedoMap;
layout(BIND(1, 2)) uniform sampler2D heightMap;
layout(std140, BIND(1, 3)) uniform Settings { vec4 tint; };
layout(std430, BIND(1, 4)) readonly buffer Positions { vec4 positions[]; };
// positions[INSTANCE_INDEX]
```

Use a uniform block for a few values (blocks are limited to roughly 16 KB) and
a storage block for long lists, which has no such small limit. Setting the same
name again replaces what it points at. These work for ordinary and procedural
draws alike. The old `setBufferTexture` / `samplerBuffer` pair is gone: use
`setStorageBuffer` and a `readonly buffer` block (`R32F` becomes `float[]`,
`RG32F` `vec2[]`, `RGBA32F` `vec4[]`).

### Procedural instancing

For things too numerous to be entities (grass, debris, rain), one entity can
drive a whole instanced draw. Add a `ProceduralInstancesComponent` next to the
usual transform, mesh and material; the engine draws the mesh `count` times and
uploads **no** per-instance data. The vertex shader works out each copy from
`INSTANCE_INDEX`, the per-frame block (camera, time, light) and material
parameters:

```cpp
world.addComponents(field,
    componeng::core::TransformComponent{},
    componeng::renderer::MeshComponent{.meshName = "blade"},
    componeng::renderer::MaterialComponent{.materialName = "grass"},
    componeng::renderer::ProceduralInstancesComponent{.count = 200000});
```

```glsl
// grass.vert: no per-instance attributes, so the material has none either
float h1 = hash(float(INSTANCE_INDEX));
vec2 cell = vec2(INSTANCE_INDEX % 512, INSTANCE_INDEX / 512) * 0.3 + h1;
vec3 root = vec3(cell.x, 0.0, cell.y);   // placed entirely in the shader
```

Things to know:

- The shader must not declare per-instance attributes (`instanceModel`, ...);
  there is no instance buffer, so they would read zero. The engine logs an
  error if it finds some.
- Each such entity is its own draw call, never merged with others that share a
  mesh and material.
- The entity's transform is used only for culling, not passed to the shader.
- Culling is **off** by default, since shader-placed instances can land outside
  the mesh's bounds. Set `.cull = true` for a static patch whose instances stay
  inside the mesh bounds (plus the material's bounds padding).

---

## Emitting and Handling Events

The event system allows loose coupling between systems.

### Defining Events

```cpp
// file: include/my_events.hpp
#pragma once
#include "componeng/ecs/entity.hpp"

namespace mygame {

struct DamageEvent {
    componeng::ecs::EntityID target;
    componeng::ecs::EntityID attacker;
    float amount;
};

struct DeathEvent {
    componeng::ecs::EntityID entity;
};

} // namespace mygame
```

### Emitting Events

```cpp
void MySystem::onUpdate(const componeng::ecs::SystemState& state) {
    // Emit an event
    state.world->emitEvent<mygame::DamageEvent>({
        .target = targetEntity,
        .attacker = attackerEntity,
        .amount = 10.0f
    });
}
```

### Handling Events

Events are stored double-buffered. Read them in a system:

```cpp
void DamageSystem::onUpdate(const componeng::ecs::SystemState& state) {
    // Get the DamageEvents emitted before this frame (buffers swap after each update)
    const auto& events = state.world->getEvents<mygame::DamageEvent>();
    
    for (const auto& event : events) {
        // Process each event
        auto& health = state.world->getComponent<mygame::HealthComponent>(event.target);
        health.current -= event.amount;
        
        if (health.current <= 0) {
            // Emit death event
            state.world->emitEvent<mygame::DeathEvent>({event.target});
        }
    }
}
```

---

## Networking

The engine has a peer-to-peer networking layer: no server is required, any
instance can connect to any other, and a game works with typed messages rather
than sockets or bytes.

### Turning it on

Networking is optional and lives in its own library, `ComponEngNet`. A game that
does not use it contains none of its code. To opt in:

```cmake
target_link_libraries(MyGame PRIVATE ComponEngNet)   # brings ComponEng along
```

```cpp
#include "componeng/net/net_plugin.hpp"

engine.add(componeng::core::DefaultPlugins{})
      .add(componeng::net::NetPlugin{})   // the resources and the system, once
      .add(MyGame{});
```

`NetPlugin` creates the `Network`, `Session`, `LanBrowser` and `EcsBridge`
resources and registers a system that updates them each frame ahead of the
systems that read the results. On cleanup it leaves the session and closes the
network. No socket is opened until you call `Network::open`. The build option
`COMPONENG_NETWORKING` (default OFF) controls whether `ComponEngNet`,
`ComponEngNetNat` and their tests are built at all.

### Defining messages

A message is a struct with a unique `kName` and one `serialize` function, which
is used for both writing and reading so the two cannot disagree:

```cpp
#include "componeng/net/network.hpp"

struct MoveMessage {
  static constexpr const char *kName = "chess.move";
  uint8_t from = 0, to = 0, promotion = 0;
  template <typename Ar> void serialize(Ar &ar) { ar(from, to, promotion); }
};
```

Supported field types: `bool`, integers, enums, `float`/`double`, `std::string`,
`std::vector`, `std::array`, other serializable structs, and the engine's `Vec2`,
`Vec3`, `Vec4` (include `componeng/net/archive_math.hpp`). Use fixed-width
integers (`uint32_t`, not `unsigned long` or `size_t`) so peers on different
platforms agree. Data from the network is untrusted: reads are bounds-checked
and a malformed message is dropped, but checking that an enum or float holds a
sensible value is up to the game.

### Opening, connecting, sending

```cpp
auto &network = world.getResource<componeng::net::Network>();

network.registerMessage<MoveMessage>();                 // reliable, in order
network.registerMessage<CursorMessage>(componeng::net::Channel::Unreliable); // may be lost
componeng::net::TransportConfig config;
config.protocolId = 0x4D594741;      // required: a number of your game's own
network.open(7777, config);          // port 0 picks a free one
network.setAcceptIncoming(true);     // on the peer that others join

network.connect("192.168.1.20:7777"); // on the peer that joins (numeric IP)
network.send(peer, MoveMessage{12, 28, 0});
network.broadcast(MoveMessage{12, 28, 0});         // every connected peer
```

`protocolId` identifies your game (and its protocol version): peers with another
value ignore each other, so two games on one network never mix. `open` refuses
to run without one. Every peer registers the same message types. Use `Channel::Reliable` for
anything that must arrive exactly once and in order (a chess move), and
`Channel::Unreliable` for what is stale a moment later (a cursor position).

### Receiving

As callbacks (run during the network update), as ECS events, or both:

```cpp
network.onMessage<MoveMessage>([](const componeng::net::Address &from,
                                 const MoveMessage &m) { ... });
network.onPeerConnected([](const componeng::net::Address &peer) { ... });

// ECS events are opt in per message type, through the EcsBridge:
world.getResource<componeng::net::EcsBridge>().forward<MoveMessage>(network);
// then, in a system, readable the frame after they arrive:
for (const auto &e : world.getEvents<
                         componeng::events::MessageReceivedEvent<MoveMessage>>())
  use(e.from, e.message);
// Peer events (PeerConnectedEvent, PeerDisconnectedEvent, ConnectFailedEvent) and
// session events need no opt-in once NetPlugin has been added
// (events/network_event.hpp, events/session_event.hpp).
```

`NetPlugin`'s system runs the network every frame. The networking core does not depend
on the ECS, so it can also be used without `NetPlugin`: construct a
`Network` yourself and call `network.update(now)` with seconds from a steady clock.

### Sessions: more than two peers

`Network` connects peers one pair at a time. For a game with several players,
use a `Session`: one peer hosts, others join, and every peer ends up connected
to every other (a mesh). Peers are named by `PeerId` (the host is 0, then 1, 2,
...), and ids are not reused while the session lives.

```cpp
auto &network = world.getResource<componeng::net::Network>();
auto &session = world.getResource<componeng::net::Session>();
session.registerMessage<PieceMoved>();      // instead of network.registerMessage
componeng::net::TransportConfig config;
config.protocolId = 0x4D594741;             // required
network.open(7777, config);

session.host({.name = "Jigsaw night"});     // peer 0
// or, on another machine:
session.join("192.168.1.20:7777");

session.onJoined([] { /* in, and connected to everyone */ });
session.onPeerJoined([](componeng::net::PeerId id) { ... });
session.onPeerLeft([](componeng::net::PeerId id,
                     componeng::net::DisconnectReason why) { ... });

session.broadcast(PieceMoved{...});         // to every other peer
session.send(2, PieceMoved{...});           // to peer 2
session.onMessage<PieceMoved>([](componeng::net::PeerId from,
                                const PieceMoved &m) { ... });
```

The **leader** is the one peer that admits joiners and answers LAN searches:
the host, and if it leaves, the peer with the lowest id. Everything else is
symmetric; a game that wants an authority (for example to settle conflicting
moves) can use the leader as one. ECS events: `SessionJoinedEvent`,
`SessionJoinFailedEvent`, `SessionPeerJoinedEvent`, `SessionPeerLeftEvent`,
`SessionLeaderChangedEvent` (all emitted once `NetPlugin` has been added) and
`SessionMessageEvent<T>`, which is opt in per type with
`bridge.forward<T>(session)` (`events/session_event.hpp`).

### Shared objects: one owner at a time

For state every peer sees and edits, such as the pieces of a shared jigsaw, use
`SharedObjects<T>`. Each object is either free or owned by exactly one peer, and
only its owner may change it, so two players cannot drag the same piece. The
session's leader decides who gets an object when several ask at once.

```cpp
struct Piece {
  float x = 0, y = 0;
  bool placed = false;
  template <typename Ar> void serialize(Ar &ar) { ar(x, y, placed); }
};
auto &session = world.getResource<componeng::net::Session>();
componeng::net::SharedObjects<Piece> pieces(session, "jigsaw.pieces"); // same name on every peer

pieces.add(pieces.newId(), Piece{...});        // e.g. the host, once, at the start

pieces.claim(id);                              // on mouse down: ask for it
pieces.onOwnerChanged([&](componeng::net::ObjectId id,
                          componeng::net::PeerId owner) { ... });
pieces.onClaimDenied([&](componeng::net::ObjectId id,
                         componeng::net::PeerId owner) { ... });

if (pieces.ownedByMe(id)) pieces.update(id, Piece{x, y, false}); // each frame while dragging
pieces.release(id, Piece{x, y, snapped});      // on mouse up: final state, object is free

if (const Piece *p = pieces.get(id)) draw(*p); // every frame, on every peer
```

The claim is a request: the game starts dragging when `onOwnerChanged` says it
owns the piece (or when `ownedByMe` turns true), and gives up if it is denied.
`update` streams unreliably, so a lost update is replaced by the next one;
`release` delivers the final state reliably, so a piece always ends where its
owner dropped it. A peer that leaves frees what it owned. A peer that joins is
sent the whole set (`onSynced` fires when it has arrived), and the set is
empty and `synced()` is false until then. State sent with `update` must fit one
packet (about 1.1 KB); `add` and `release` can be larger.

Callbacks report what other peers did, and the leader's decisions about this
peer's claims. Ownership operations need an active session; `add`, `remove` and
`get` also work on a set used alone. Peers are trusted to play by the rules:
this keeps friends in step, it does not stop a modified client from cheating.

### Finding games on the local network

A hosting session answers LAN searches by default (`SessionConfig::advertiseOnLan`).
To list them, use the world's `LanBrowser`:

```cpp
auto &network = world.getResource<componeng::net::Network>();
auto &session = world.getResource<componeng::net::Session>();
auto &browser = world.getResource<componeng::net::LanBrowser>();
browser.start(network.config().protocolId); // same value on every peer of a game
// each frame, until the player picks one:
for (const componeng::net::LanSessionInfo &s : browser.sessions())
  show(s.name, s.peers, s.maxPeers);
session.join(chosen);                       // a LanSessionInfo
```

Searching asks the broadcast address once a second; nothing is sent while idle.
If two hosts on one machine use the same discovery port, only one of them hears
a given search.

### Playing over the internet

Behind a home router a peer's own address is no use to anyone outside, and the
router drops packets it did not expect. The engine gets through with STUN and
hole punching, and no server of your own:

1. **Each peer asks a public STUN server what its address looks like from
   outside.** The defaults are Google's and Cloudflare's public servers; they
   are third-party services with no guarantee, and they see your IP.
2. **The peers swap those addresses themselves**, as a short *invite code*
   (`0K10-R218-2E45-0`) read out, pasted into a chat, or sent any way you like.
   STUN cannot introduce peers to each other; this step is yours (or your
   game's lobby).
3. **Both send to each other at about the same moment**, which makes each router
   let the other's packets in.

Internet play is a second opt-in on top of networking: link `ComponEngNetNat` and
add `NatPlugin` (it requires `NetPlugin`), which creates a `NatTraversal` for the
`Network` before it opens, as it has to (it wraps the socket). A game that only
plays on a LAN leaves it out.

```cpp
auto &network = world.getResource<componeng::net::Network>();
auto &session = world.getResource<componeng::net::Session>();
auto &nat = world.getResource<componeng::net::NatTraversal>(); // from NatPlugin
componeng::net::TransportConfig config;
config.protocolId = 0x4D594741;             // required
network.open(0, config);
nat.onDiscovery([&](bool ok, const componeng::net::NatInfo &info) {
  if (ok) show(nat.inviteCode());           // "0K10-R218-2E45-0": give this to the other player
});
nat.discoverPublicAddress();                // a second or two

// The player being joined, once they have the joiner's code:
session.expectJoiner(addressFromCode);      // or network.punch(address) without a session
// The joiner, with the host's code:
componeng::net::Address host;
if (componeng::net::decodeInvite(codeTypedByPlayer, host))
  session.join(host);
```

`nat.connectToInvite(code)` does the decode and `connect` for a plain `Network`.
Peers that join later need no codes: the session's leader introduces them to
each other. Raise `TransportConfig::connectTimeout` (default 5 s) if players
exchange codes slowly.

**It works through most home routers, and not through all.** A router that
gives each destination a different public port (a *symmetric* NAT, common on
mobile data, some campus and company networks) cannot be punched through, as the
address STUN reports is only valid toward the STUN server. `nat.natType()` says
which you have (`Cone` is fine, `Symmetric` is not), once discovery is done.
A symmetric peer can still *connect to* a host that is reachable without
punching (a public IP, a forwarded port, or a "full cone" router). For the rest only a relay (TURN) helps, which the engine does not provide.
Peers on the same home network as each other, reaching each other through the
router's public address, may also fail ("hairpinning"); use the LAN address
there.

### Scope

LAN play and direct-IP play work, as does internet play through ordinary home
routers, for up to a handful of peers (every peer keeps a connection to every
other, so keep `maxPeers` a few under `TransportConfig::maxConnections`). Two
peers that stay connected to the rest but lose contact with each other are not
reconnected.

---

## Complete Example

Here's a simplified version of how the example game works:

```cpp
// main.cpp
#include "componeng/core/default_plugins.hpp"
#include "componeng/core/engine.hpp"
#include "componeng/core/transform_component.hpp"
#include "componeng/ecs/world.hpp"
#include "componeng/physics/collider_component.hpp"
#include "componeng/physics/rigidbody_component.hpp"
#include "componeng/renderer/component/material_component.hpp"
#include "componeng/renderer/component/mesh_component.hpp"

#include "player_controller.hpp"  // Custom system

class Game : public componeng::core::IPlugin {
public:
    void build(componeng::core::Engine& engine) override {
        engine.world().registerSystem<PlayerController>(componeng::ecs::SystemGroup::Simulation);
    }

    void ready(componeng::ecs::World& world) override {
        // Create 100 cubes with physics
        for (int i = 0; i < 100; ++i) {
            componeng::ecs::EntityID entity = world.createEntity();
            
            float x = static_cast<float>(i % 10) * 2.0f;
            float z = static_cast<float>(i / 10) * 2.0f;
            
            world.addComponents(entity,
                componeng::core::TransformComponent{
                    .position = {x, 10.0f, z},
                    .rotation = {0.0f, 0.0f, 0.0f},
                    .scale = {1.0f, 1.0f, 1.0f}
                },
                componeng::renderer::MeshComponent{.meshName = "cube"},
                componeng::renderer::MaterialComponent{.materialName = "default_diffuse"},
                componeng::renderer::ColorComponent{
                    .color = {1.0f, 0.5f, 0.2f, 1.0f}
                },
                componeng::physics::RigidBodyComponent{
                    .type = componeng::physics::RigidBodyComponent::Type::Dynamic,
                    .mass = 1.0f,
                    .restitution = 0.5f
                },
                componeng::physics::ColliderComponent{
                    .type = componeng::physics::ColliderType::Box,
                    .transform = {
                        .position = {0.0f, 0.0f, 0.0f},
                        .rotation = {0.0f, 0.0f, 0.0f},
                        .scale = {1.0f, 1.0f, 1.0f}
                    }
                }
            );
        }
    }

    void cleanup(componeng::ecs::World& world) override {
        // Cleanup if needed
    }
};

int main() {
    componeng::core::Engine engine;
    engine.add(componeng::core::DefaultPlugins{}).add(Game{}).run();
    return 0;
}
```

---

## Common Patterns

### Adding/Removing Components at Runtime

```cpp
void PowerUpSystem::onUpdate(const componeng::ecs::SystemState& state) {
    std::vector<componeng::ecs::EntityID> expired;
    state.world->query().with<mygame::PowerUpComponent>().each(
        [state, &expired](auto item) {
            bool expiredNow = false;
            componeng::ecs::modify<mygame::PowerUpComponent>(
                item, [&](auto& powerUp) {
                    powerUp.duration -= state.deltaTime;
                    expiredNow = powerUp.duration <= 0;
                });
            if (expiredNow) {
                expired.push_back(item.entity());
            }
        }
    );

    // Structural changes are applied after iteration, not from inside it.
    for (auto entity : expired) {
        state.world->removeComponent<mygame::PowerUpComponent>(entity);
    }
}
```

### Creating Entities from Templates

```cpp
componeng::ecs::EntityID createEnemy(componeng::ecs::World& world,
                                     const componeng::core::Vec3& position) {
    componeng::ecs::EntityID enemy = world.createEntity();
    world.addComponents(enemy,
        componeng::core::TransformComponent{.position = position},
        componeng::renderer::MeshComponent{.meshName = "enemy"},
        componeng::renderer::MaterialComponent{.materialName = "default_diffuse"},
        mygame::HealthComponent{50.0f, 50.0f},
        mygame::AIComponent{}
    );
    return enemy;
}
```

### Frame-Rate Independent Movement

```cpp
void MovementSystem::onUpdate(const componeng::ecs::SystemState& state) {
    state.world->query()
        .with<componeng::core::TransformComponent, mygame::VelocityComponent>()
        .each([state](auto item) {
            const auto& velocity =
                componeng::ecs::get<mygame::VelocityComponent>(item);
            componeng::ecs::modify<componeng::core::TransformComponent>(
                item, [&](auto& transform) {
                    transform.position += velocity.linear * state.deltaTime;
                });
        });
}
```