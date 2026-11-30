# ComponEng Design Document

## Overview

ComponEng is an archetype-based Entity-Component-System (ECS) game engine built in C++23. The architecture is designed around three core pillars:

1. **ECS Core** - Data-oriented entity management with cache-efficient archetype storage
2. **Rendering** - RHI-based Vulkan and OpenGL 4.6 backends with dynamic batching
3. **Physics** - Fixed-timestep simulation with impulse-based collision resolution

Public code lives under `componeng::*` namespaces: `core`, `ecs`, `input`, `camera`, `physics`, `renderer`, `window`, `ui`, and so on. Window code is `componeng::window` (`include/componeng/window/`); UI code is `componeng::ui` (`include/componeng/ui/`). Neither is in `core` any more.

## Build

CMake 3.25+, C++23. Configure with, for example, `cmake -S . -B build -DRENDERER_BACKEND=opengl` (or `vulkan`, the default).

Targets: `ComponEng` (static engine library), `ComponEd` (editor library), `Demo`, `Editor`, plus 25 default test executables. With `COMPONENG_NETWORKING=ON`, `ComponEngNet` and `ComponEngNetNat` are also built.

Options: `RENDERER_BACKEND` (`opengl` or `vulkan`), `COMPONENG_DEBUG_UI` (ON), `COMPONENG_PROFILING` (OFF), `COMPONENG_NETWORKING` (OFF), `COMPONENG_WERROR` (ON), `EXCLUDE_EXAMPLE` (OFF).

## System Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                         Engine                                  │
│          (owns the World and the plugins, runs the loop)        │
├─────────────────────────────────────────────────────────────────┤
│  plugins: DefaultPlugins + game/editor plugins                  │
│  runner:  plugin loop (WindowPlugin) or fixed-rate headless     │
└─────────────────────────────────────────────────────────────────┘
           │
           ▼
┌─────────────────────────────────────────────────────────────────┐
│                         World                                   │
│                 (Central ECS Coordinator)                       │
├─────────────────────────────────────────────────────────────────┤
│  ComponentRegistry    │  EntityManager                          │
│  ArchetypeManager     │  SystemManager                          │
│  ThreadPool           │  EventBus                               │
│  ResourceManager      │                                         │
└─────────────────────────────────────────────────────────────────┘
```

## Core Subsystems

### 1. Engine and plugins (`core/engine.hpp`, `core/plugin.hpp`)

The `Engine` owns the `World` and a list of plugins and drives the frame loop. On
its own it is a bare world; everything else is a plugin (`IPlugin`):

- **WindowPlugin**: GLFW window, the render device, ImGui, and the windowed main loop (becomes the engine's runner)
- **InputPlugin**: `InputState`/`ActionState`, `InputSystem` (PreUpdate), `InputBufferSystem` (FrameEnd)
- **PhysicsPlugin**, **CameraPlugin**, **AudioPlugin**: their components, resources and systems
- **RenderPlugin**: mesh/material/light/skybox/LOD/procedural-instance components, the `AssetManager` with built-in assets, and the LOD, culling, batching and render systems. Requires `WindowPlugin` and `CameraPlugin`
- **DefaultPlugins**: Window, Input, Physics, Camera, Audio and Render, with per-plugin `disable<>()` and `window` config
- **EditorPlugin**: camera/UI tools for the standalone `Editor` app; the editor adds no game plugin (it disables audio and physics)
- **NetPlugin** / **NatPlugin** (separate libraries): networking, and internet play on top of it

A plugin has three phases: `build(Engine&)` when added (register components,
resources, systems), `ready(World&)` once all are built (open, load, create
entities) and `cleanup(World&)` in reverse order after the systems are destroyed.
`engine.require<P>()` inside `build` pulls in a dependency first.

**Key Methods**:
```cpp
template <typename P> Engine& add(P plugin); // build now; throws on a duplicate
template <typename P> void require();        // inside build(): make sure P is built first
void initialize();                           // every plugin's ready(), then create systems
void update(double deltaTime);               // one frame of systems
void shutdown();                             // destroy systems, cleanup plugins in reverse
void run();                                  // initialize, runner, shutdown
void setRunner(Runner runner);               // replace the frame loop
```

### 2. World (`ecs/world.hpp`)

The `World` class is the central coordinator that provides the public API for all ECS operations:

**Owned Subsystems**:
| Manager | Purpose |
|---------|---------|
| `ComponentRegistry` | Maps C++ types to compact ComponentIDs |
| `EntityManager` | Entity creation/destruction, ID recycling |
| `ArchetypeManager` | Creates/stores archetypes by signature |
| `SystemManager` | System registration and execution ordering |
| `ThreadPool` | Parallel task execution for systems |
| `EventBus` | Systems can emit and retrieve events |
| `ResourceManager` | Type-indexed resources (InputState/ActionState, MainCamera) |

**Key Template Methods**:
```cpp
EntityID createEntity();                                   // Create new entity
void destroyEntity(EntityID);                              // Destroy entity
template <typename T> void addComponent(EntityID, T);       // Add component
template <typename T> void removeComponent(EntityID);      // Remove component
template <typename T> bool hasComponent(EntityID);          // Check component presence
template <typename T> T& getComponent(EntityID);            // Mutable ref (bumps version)
template <typename T> const T& readComponent(EntityID);     // Read-only ref
template <typename T> void registerComponent();             // Register component type
template <typename T>
std::shared_ptr<T> registerSystem(SystemGroup group = SystemGroup::Simulation);
Query<> query();                                            // .with<Ts...>(), get/set/modify
template <typename T> void emitEvent(const T& event);       // Emit typed event
template <typename T> const std::vector<T>& getEvents();    // Read emitted events
template <typename T> void setResource(T&& value);          // Set shared resource
template <typename T> T& getResource();                     // Get shared resource
```

### 3. Entity Management (`ecs/entity.hpp`)

**Type Definitions**:
```cpp
using EntityID    = std::uint32_t;   // Unique entity identifier
using ComponentID = std::uint8_t;    // Component type identifier
using ArchetypeID = std::uint16_t;   // Archetype identifier
using Signature   = std::bitset<MAX_COMPONENTS>;  // Component presence mask
```

**Constraints**:
- `MAX_ENTITIES = 100000` - Maximum concurrent entities
- `MAX_COMPONENTS = 64` - Maximum distinct component types
- `MAX_ARCHETYPES = 256` - Maximum unique archetype combinations
- Entity ID 0 is reserved as `INVALID_ENTITY`; `INVALID_ARCHETYPE` is `MAX_ARCHETYPES`

### 4. EntityManager (`ecs/entity_manager.hpp`)

Manages entity lifecycle with a free-list for ID recycling:

```
┌────────────────────────────────────────┐
│           EntityManager                │
├────────────────────────────────────────┤
│  m_freeIDs: queue<EntityID>            │
│  m_entityRecords: vector<EntityRecord> │
│  (count = records.size() - free.size())│
└────────────────────────────────────────┘
```

**EntityRecord** (per-entity metadata; the signature lives in the archetype):
```cpp
struct EntityRecord {
    std::uint32_t row = 0;
    std::uint32_t generation = 0; // Even = destroyed, Odd = alive
    ArchetypeID archetypeId = INVALID_ARCHETYPE;
};
```

### 5. ComponentRegistry (`ecs/component_registry.hpp`)

Maps C++ types to runtime component IDs:

```
┌─────────────────────────────────────────┐
│         ComponentRegistry               │
├─────────────────────────────────────────┤
│  m_idByTypeIndex: vector<ComponentID>   │
│  m_nameToID: unordered_map<string_view, │
│              ComponentID>               │
│  m_componentInfos: array<ComponentInfo> │
│  m_nextComponentID: ComponentID         │
└─────────────────────────────────────────┘
```

**ComponentInfo** (runtime metadata per type):
```cpp
struct ComponentInfo {
    const char* name;                         // T::component_name
    size_t size;                              // sizeof(T)
    size_t alignment;                         // alignof(T)
    void (*destructor)(void*);                // Non-trivial types only
    nlohmann::json (*serializer)(const void*);
    void* (*deserializer)(const nlohmann::json&);
    void (*deleter)(void*);
};
```

### 6. Archetype System

The archetype system provides cache-efficient component storage:

#### ArchetypeManager (`ecs/archetype/archetype_manager.hpp`)

```cpp
class ArchetypeManager {
    array<Archetype, MAX_ARCHETYPES> m_archetypes;
    unordered_map<Signature, ArchetypeID> m_signatureToArchetypeID;
    size_t m_archetypeCount = 0;
};
```

#### Archetype (`ecs/archetype/archetype.hpp`)

Entities with identical component sets are grouped into archetypes:

```
┌─────────────────────────────────────────────────┐
│                   Archetype                     │
├─────────────────────────────────────────────────┤
│  m_columns: vector<ComponentColumn>             │
│  m_rowToEntity: vector<EntityID>                │
│  m_signature: Signature                         │
└─────────────────────────────────────────────────┘
```

**ComponentColumn** - Contiguous storage for one component type:
- Uses aligned allocation for proper type alignment
- Stores components as raw bytes with calculated stride
- Uses swap-remove for O(1) removal
- Carries a monotonic `ColumnVersion` (`uint64_t`, starts at 0) that is bumped
  whenever the column is, or may have been, written
- Carries one monotonic `RowVersion` per row, so caches can tell which component
  instances changed inside a column

**Versions and access** - an archetype hands out columns two ways:
```cpp
const ComponentColumn& readColumn(ComponentID) const;  // no version change
ComponentColumn&       writeColumn(ComponentID);       // bumps versions
ColumnVersion          columnVersion(ComponentID) const;
RowVersion             rowVersion(ComponentID, size_t row) const;
```
Adding or removing a row also bumps every affected column and gives moved/new
rows fresh row versions. A consumer that remembers a version can detect writes
by comparing for inequality. `ColumnVersion` is a cheap coarse check per
archetype; `RowVersion` identifies one component instance and stays unique even
when a row is reused, so a cache cannot mistake a new entity for an old one.
Row versions are atomic and may be bumped on worker threads. Coarse column
versions are flushed once on the calling thread after a query finishes.

**Entity Movement Flow**:
```
Entity with signature {Transform, Mesh} 
         │
         ▼ addComponent(RigidBody)
         │
         ▼ creates/moves to new archetype
         │
    New archetype {Transform, Mesh, RigidBody}
```

### 7. Query System (`ecs/query.hpp`)

Type-safe iteration over entities matching component requirements. A query
declares which components an entity must have with `with<Ts...>()`. Mutability
is decided at access time by the proxy handed to the callback:

```cpp
// Both components are required. Transform is read, Mesh may be modified.
auto query = world.query()
                 .with<TransformComponent, MeshComponent>();

// Each callback receives one QueryItem. get<T>() is const-only; set<T>() and
// modify<T>() write and bump that component instance's row version.
query.each([](auto item) {
    const auto& t = componeng::ecs::get<TransformComponent>(item);
    componeng::ecs::modify<MeshComponent>(item, [](auto& m) {
        // Process entity
    });
});

// Iterate with EntityID
query.eachWithEntity([](EntityID e, auto item) {
    // Process entity with ID
});

// Parallel execution using ThreadPool
query.eachParallel(threadPool, [](auto item) {
    componeng::ecs::modify<MeshComponent>(item, [](auto& m) {
        // Process in parallel
    });
});

// Exclude entities with certain components (does not appear in the callback)
query.exclude<ColliderComponent>();
```

`with<>()` takes any number of types and can be chained with `exclude<>()`.
A component may be declared only once (declaring it twice is a compile error).

**Versioning.** `set<T>()` and `modify<T>()` bump T's per-row version at the
write site, so only rows that were actually opened for writing look changed to
caches. The mutable reference handed to `modify` is scoped to its callback, so
it cannot escape and be written later without another bump. The query flushes a
single coarse column-version bump per matching, non-empty archetype when it
finishes; a cache can skip a wholly unchanged archetype with one compare.
Read-only access never touches either version, and neither do archetypes the
query does not match or that have no entities. For range-for iteration the
flush happens when the iterator is destroyed, including early `break`s.
Parallel tasks bump disjoint row versions on worker threads; the coarse counter
is always bumped on the calling thread after `waitAll()`.

**Chunks.** `eachChunk(fn)` (and `eachChunkParallel(pool, fn)`) hand the
callback one archetype at a time instead of one entity at a time, as a
`QueryChunk`. It exposes what only the archetype knows: `size()` (rows),
`archetypeId()`, `entity(row)`, `version<T>()` (T's current column version),
`rowVersion<T>(row)` (one component instance's version), `get<T>(row)` /
`set<T>(row, value)` / `modify<T>(row, fn)`, and `data<T>()` (a **const**
contiguous array indexed by row). Loop
`for (row = chunk.begin(); row < chunk.end(); ++row)`; in the parallel variant
each task gets a sub-range. There is no mutable `dataMut<T>()`: go through
`set<T>(row, value)` or `modify<T>(row, fn)` so the row version is recorded.

```cpp
world.query().with<TransformComponent, MeshComponent>().eachChunk(
    [](const auto& chunk) {
        const TransformComponent* t = componeng::ecs::data<TransformComponent>(chunk);
        for (size_t row = chunk.begin(); row < chunk.end(); ++row) {
            componeng::ecs::modify<MeshComponent>(chunk, row, [](auto& m) {
                // m is writable here; t[row] can only be read
            });
        }
    });
```

A write access is a statement of intent: the row version is bumped even if the
callback ends up not changing the value. Use `get<>()` wherever you only look;
the finer-grained access is what lets systems such as culling avoid invalidating
meshes for an unchanged frame.

#### Transform matrix cache (`renderer/transform_matrix_cache.hpp`)

Culling and batching both need each renderable's model matrix. The shared
`TransformMatrixCache` (a World resource, filled by `refreshTransformMatrices`)
keeps those matrices per archetype, row-aligned with the Transform column. It
uses both levels of versioning:

- **Coarse version unchanged** - nothing wrote the column or added/removed a
  row, so every matrix is valid. The archetype costs one integer compare,
  however many entities it holds.
- **Coarse version changed** - inspect each row's `RowVersion` and recompute
  only rows whose version differs from the one the matrix was built from.
  Structural changes give swapped and newly allocated rows fresh versions, so
  a cache entry can never be reused for a different entity.

Mutations must be expressed through a versioning access path
(`ecs::set<TransformComponent>(item, value)`,
`ecs::modify<TransformComponent>(item, fn)`, `world.getComponent<T>()`,
`addComponent`, ...). Query writes are scoped to `set`/`modify`, so the mutable
reference cannot escape. Outside a query, call `world.getComponent<T>()` at the
write site; retaining that reference across frames and writing through it later
bypasses versioning. Anything that only inspects a transform should use
`get<TransformComponent>()` or `world.readComponent<T>()` so it invalidates
nothing.

### 8. System Architecture (`ecs/system.hpp`, `ecs/system_manager.hpp`)

#### System Interface
```cpp
class ISystem {
public:
    virtual void onUpdate(const SystemState& state) = 0;
    virtual void onCreate(const SystemState& state);  // Optional
    virtual void onDestroy(const SystemState& state); // Optional
};

struct SystemState {
    World* world;       // Pointer to world for queries
    float deltaTime;   // Frame delta time
};
```

#### System Groups (Execution Order)
```cpp
enum class SystemGroup {
    PreUpdate,     // Runs first, e.g., InputSystem, networking
    Simulation,    // Physics, logic, editor tools, e.g., PhysicsSystem
    Presentation,  // Culling, batching, rendering, e.g., RenderSystem
    FrameEnd       // Rolls the frame over, e.g., InputBufferSystem
};
```

All four groups run every frame; there is no editor-only run mode. Explicit ordering constraints (`addSystemDependencies`, `addSystemBefore`) only apply within a group, and invalid or cyclic constraints throw when systems are created.

#### SystemManager
- Prevents duplicate system registration
- Creates all systems and passes them a `SystemState` with the world pointer
- Updates all systems each frame in group order
- Destroys systems in reverse execution order on shutdown

### 9. Thread Pool (`ecs/thread_pool.hpp`)

Fixed-size worker thread pool for parallel task execution:

```cpp
class ThreadPool {
    vector<thread> m_workers;
    queue<function<void()>> m_tasks;
};
```

Used by Query::eachParallel() for distributing entity processing across threads.

### 10. Events (`events/event_bus.hpp`)

Double-buffered event system:

```cpp
class EventBus {
    unordered_map<type_index, unique_ptr<IEventQueue>> m_queues;
};
```

**EventQueue** (per-event-type):
```cpp
template<typename EventType> class EventQueue {
    vector<EventType> m_read;   // Read buffer
    vector<EventType> m_write;  // Write buffer
};
```

Usage:
```cpp
world.emitEvent<CollisionEvent>(event);
const auto& events = world.getEvents<CollisionEvent>();
```

---

## Components

| Component | Header | Fields |
|-----------|--------|--------|
| `TransformComponent` | `core/transform_component.hpp` | `position`, `rotation`, `scale` (Vec3 each) |
| `MeshComponent` | `renderer/component/mesh_component.hpp` | `meshName`, `meshID`, `visible`, `culled`, `fade`, `fadeMeshID` |
| `MaterialComponent` | `renderer/component/material_component.hpp` | `materialName`, `materialID` |
| `CameraComponent` | `camera/camera_component.hpp` | `fov`, `aspectRatio`, `nearPlane`, `farPlane`, `viewProjectionMatrix`, `projectionMatrix`, `viewMatrix` |
| `RigidBodyComponent` | `physics/rigidbody_component.hpp` | `type` (Static/Dynamic/Kinematic), `velocity`, `mass`, `restitution` |
| `ColliderComponent` | `physics/collider_component.hpp` | `type` (Box/Sphere), `transform`, `isTrigger` |

---

## Systems

### InputSystem (`input/input_system.hpp`)
- **Group**: PreUpdate
- **Purpose**: Reads the `InputState` resource (filled by `WindowPlugin`) and fills `ActionState`
- **Runs**: Before simulation systems

### CameraSystem (`camera/camera_system.hpp`)
- **Group**: Presentation
- **Purpose**: Computes camera view/projection matrices (`viewProjectionMatrix`, plus sky view/projection); movement belongs to game/editor systems

### PhysicsSystem (`physics/physics_system.hpp`)
- **Group**: Simulation
- **Purpose**: Fixed 60Hz timestep, gravity integration, collision detection/response
- **Features**:
  - Accumulator pattern for fixed timestep
  - Impulse-based collision resolution
  - Parallel gravity integration via ThreadPool

### RenderSystem (`renderer/render_system.hpp`)
- **Group**: Presentation
- **Purpose**: Renders all visible entities with batching
- **Features**:
  - Frustum culling
  - Dynamic batching by (mesh, material), sorted by shader/texture/material/mesh
  - Instanced draws through `rhi::IDevice::drawIndexed` (works on both backends)

---

## Rendering Pipeline

### Architecture
```
┌─────────────────────────────────────────────────────────────┐
│                      BatchingSystem                         │
│  one pass over Transform + Mesh + Material entities         │
├─────────────────────────────────────────────────────────────┤
│  material->writeInstanceData() writes each entity straight  │
│  into the flat buffer of its (mesh, material) batch         │
└─────────────────────────────────────────────────────────────┘
                            │
                            ▼
┌─────────────────────────────────────────────────────────────┐
│                       RenderQueue                           │
│  pooled RenderBatch { mesh, material, shader, texture,      │
│                       instanceCount, instanceData[] }       │
├─────────────────────────────────────────────────────────────┤
│  sorted by shader, texture, material, mesh                  │
└─────────────────────────────────────────────────────────────┘
                            │
                            ▼
┌─────────────────────────────────────────────────────────────┐
│                       RenderSystem                          │
│  skips redundant shader / uniform / texture binds between   │
│  consecutive batches, uploads each batch, draws instanced   │
└─────────────────────────────────────────────────────────────┘
                            │
                            ▼
┌─────────────────────────────────────────────────────────────┐
│                       rhi::IDevice                          │
│              (Abstract GPU command interface)                │
├─────────────────────────────────────────────────────────────┤
│  buffers, images, samplers, shaders, pipelines, bind groups │
│  renderings, draws, barriers, timers and ImGui              │
└─────────────────────────────────────────────────────────────┘
                            │
                    ┌───────┴───────┐
                    ▼               ▼
┌────────────────────────┐  ┌────────────────────────┐
│       GLDevice         │  │       VulkanDevice      │
│      OpenGL 4.6        │  │       Vulkan 1.3       │
└────────────────────────┘  └────────────────────────┘
```

### Rendering Flow
1. **Query**: Query all entities with TransformComponent, MeshComponent, MaterialComponent
2. **LOD**: `LodSystem` picks each `LodComponent` entity's mesh from its distance
   to the camera, or from the fraction of the screen's height it covers when
   the component has a `size` (or hides it beyond the last level). A level
   change cross-fades over `RenderSettings::lodFadeSeconds` when `lodDither` is
   on: `LodSystem` puts the old mesh in `MeshComponent::fadeMeshID` and a
   signed `fade`, and `BatchingSystem` writes two instances, one per mesh,
   whose `instanceFade` values are complementary. The fragment shader discards
   on a screen-space dither pattern, so the two meshes tile the pixels between
   them. Materials whose shader lacks `instanceFade` keep the hard switch
3. **Culling**: Test each entity's AABB against view frustum planes
4. **Batching**: Group visible entities by (meshID, materialID); each entity's
   instance data is written directly into its batch's flat buffer. Model matrices
   come from the shared `TransformMatrixCache`, keyed by archetype and indexed by
   row, not from a per-entity cache. An entity with a `ProceduralInstancesComponent`
   becomes one data-less batch of `count` instances instead (the shader places
   them from `gl_InstanceID`); the render step skips its buffer upload and
   instance attributes
5. **Sorting**: Order batches opaque first, then by (shaderID, textureID,
   materialID, meshID) so draws sharing GPU state are adjacent. "Opaque" is the
   material's `MaterialType` (`Opaque` and `Cutout`)
6. **Upload**: Write each batch's instance data to its GPU buffer, once
7. **Depth pre-pass** (`RenderSettings::depthPrepass`): Draw the opaque and
   `Cutout` batches depth-only via
   `Shader::program(Shader::Variant::DepthOnly)` (the shader's vertex stage plus
   an empty fragment stage), colour writes off. A `Cutout` material, or a batch
   with LOD-fading instances, uses
   `Shader::program(Shader::Variant::AlphaTestedDepth)` instead: its fragment
   stage is compiled with `COMPONENG_DEPTH_PREPASS` defined, with the albedo
   bound, so `discard` cuts the same holes in depth as in colour
8. **Opaque colour pass**: Draw the opaque batches again, shaded, with depth
   test `Equal` and depth writes off, so only the nearest surface at each pixel
   runs the fragment shader. Then the sky
9. **Transparent pass**: Draw `Transparent` batches with their own `RenderState`
10. **Post-process** (`RenderSettings::antiAliasing`, `renderScale`): With FXAA
   on, or a render scale other than 1, steps 7 to 9 are drawn into off-screen
   `rhi::IImage` colour/depth targets (the window's viewport size times the scale),
   and `PostProcessPass` copies the colour image onto the window through the
   `post_process` shader, smoothing the edges when FXAA is on. Otherwise, or
   without a `post_process` shader, the scene is drawn straight to the window
11. **Draw** (both passes): Bind the material's extra textures and uniform/storage
   blocks (`IMaterial::setTexture` / `setUniformBuffer` / `setStorageBuffer`),
   then issue one instanced `rhi::IDevice::drawIndexed` per batch, skipping
   shader, bind-group and mesh rebinds that did not change

### RenderQueue (`renderer/batching/render_queue.hpp`)

```cpp
struct RenderBatch {
    core::HandleID meshID, materialID, shaderID, textureID;
    bool transparent = false;         // Transparent batches draw last
    uint32_t instanceCount = 0;
    bool procedural = false;          // No instanceData; shader uses instance index
    bool fading = false;              // Some instances carry instanceFade
    bool depthPrepass = true;         // Participates in the opaque depth pre-pass
    std::vector<float> instanceData;  // instanceCount * stride floats, packed
};
```

The queue's batches live in a pool that survives `clear()`, so a steady scene
builds its queue without allocating. Only batches that received at least one
instance this frame exist.

### Instance Buffer Layout
The layout is reflected from the shader's instance attributes (location >= 3).
For the built-in diffuse shader that is `instanceModel` (mat4), `instanceColor`
(vec4) and `instanceFade` (float):
- stride = 84 bytes
- divisor = 1 (per-instance)

---

## Physics System

### Collision Detection (`physics/collision_detection.hpp`)

**Supported Tests**:
| Test | Function |
|------|----------|
| AABB vs AABB | `testBoxBox()` |
| Sphere vs Sphere | `testSphereSphere()` |
| AABB vs Sphere | `testBoxSphere()` |
| Sphere vs AABB | `testSphereBox()` (reversed normal) |

**CollisionInfo**:
```cpp
struct CollisionInfo {
    Vec3 normal;    // Direction from A to B
    float penetration;  // Overlap depth
};
```

### Physics Flow
```
1. Query movable bodies (TransformComponent + RigidBodyComponent) and all colliders
2. Apply gravity (parallel via ThreadPool)
3. Integrate velocity: position += velocity * dt
4. Broad-phase: sweep and prune over conservative world-space AABBs
5. Narrow-phase: Dispatch candidate pairs to the appropriate collision test (parallel via ThreadPool)
6. Response: Impulse-based with position correction
```

### Fixed Timestep
The step length is the `PhysicsConfig::fixedTimeStep` resource (default 1/60 s),
and the accumulator is per `PhysicsSystem`:
```cpp
m_accumulatedTime += state.deltaTime;
const auto& config = state.world->getResource<PhysicsConfig>();
while (m_accumulatedTime >= config.fixedTimeStep) {
    m_accumulatedTime -= config.fixedTimeStep;
    // gravity/integration, collider gathering, sweep-and-prune broad phase,
    // parallel narrow phase, then impulse response and collision events
}
```

---

## Resources

### ResourceManager (`ecs/resource_manager.hpp`)

Type-indexed shared resources accessible by systems. `InputState`/`ActionState`
live in `input/`, `MainCamera` in `camera/`:

```cpp
world.setResource(input::InputState{});
world.setResource(camera::MainCamera{...});

auto& input = world.getResource<input::InputState>();
auto& cam = world.getResource<camera::MainCamera>();
```

### AssetManager (`renderer/asset_manager.hpp`)

A `World` resource, constructed with an `rhi::IDevice&` (and optional `ThreadPool`),
not a static singleton:

```
┌──────────────────────────────────────────────────────┐
│                     AssetManager                     │
├──────────────────────────────────────────────────────┤
│  m_shaders/m_textures/m_materials/m_meshes/m_buffers │
│      : unordered_map<core::Name, HandleID>           │
│  m_*Resources: vector<unique_ptr<...>>               │
│  m_device, m_threadPool (borrowed)                   │
└──────────────────────────────────────────────────────┘
```

Queued loads are finalized on first use; assets are cached by `core::Name` and
lookups return const references (or `IMaterial&` for materials).

---

## Render Device Abstraction

### RHI (`renderer/backend/api/rhi/`)

The rendering API is `rhi::IDevice`. It owns resource creation and explicit
command submission: buffers, images, samplers, shader modules, bind groups,
graphics and compute pipelines, renderings, draws, barriers and timers.

The implementations are `opengl::GLDevice` for OpenGL 4.6 and
`vulkan::VulkanDevice` for Vulkan 1.3. The renderer uses the same RHI command
surface for both backends.

---

## Data Flow Diagram

```
┌─────────────┐     ┌─────────────┐     ┌─────────────┐
│ Plugin build│────▶│  Register   │────▶│   Create    │
│ (IPlugin)   │     │Components   │     │   Systems   │
└─────────────┘     └─────────────┘     └─────────────┘
                                              │
       ┌────────────────┬────────────────┬────────────────┬────────────────┐
       │                │                │                │                │
       ▼                ▼                ▼                ▼
       ┌─────────────┐  ┌─────────────┐  ┌───────────────┐  ┌───────────┐
       │  PreUpdate  │  │ Simulation  │  │ Presentation  │  │ FrameEnd  │
       │   Systems   │  │   Systems   │  │    Systems    │  │  Systems  │
       └─────────────┘  └─────────────┘  └───────────────┘  └───────────┘
              │                │                 │                │
         InputSystem      PhysicsSystem      CameraSystem    InputBufferSystem
                                             RenderSystem
              │                │                 │                │
              ▼                ▼                 ▼                ▼
         InputState       Collision           Render          InputState /
         ActionState      Events              Output          ActionState rollover
```

---

## Class Relationship Summary

| Class | Owned By | Dependencies |
|-------|----------|--------------|
| `Engine` | - | `World`, plugins, optional `Runner` |
| `World` | `Engine` | All ECS managers |
| `ComponentRegistry` | `World` | `Entity` types |
| `EntityManager` | `World` | `EntityRecord` |
| `ArchetypeManager` | `World` | `Archetype` |
| `Archetype` | `ArchetypeManager` | `ComponentColumn`, `AlignedBuffer` |
| `SystemManager` | `World` | `ISystem` |
| `ThreadPool` | `World` | std::thread |
| `EventBus` | `World` | `EventQueue` |
| `ResourceManager` | `World` | `IResource` |
| `Window` | `World` resource (created by `WindowPlugin`) | GLFW, `rhi::IDevice` |
| `GLDevice` / `VulkanDevice` | `World` resource via `unique_ptr<rhi::IDevice>` | OpenGL 4.6 / Vulkan 1.3 |
| `RenderSystem` | `SystemManager` | `RenderQueue`, `AssetManager`, `rhi::IDevice` |
| `PhysicsSystem` | `SystemManager` | `CollisionDetection`, `PhysicsConfig` |

---

## File Structure

```
include/componeng/
├── audio/        audio_component.hpp, audio_manager.hpp, audio_plugin.hpp,
│                 audio_system.hpp, sound.hpp
├── camera/       camera_component.hpp, camera_math.hpp, camera_plugin.hpp,
│                 camera_system.hpp, main_camera.hpp
├── core/         default_plugins.hpp, engine.hpp, plugin.hpp, profiling.hpp,
│                 string_interner.hpp, transform_component.hpp, types.hpp, math/
├── ecs/          component_registry.hpp, entity.hpp, entity_manager.hpp,
│                 query.hpp, resource_manager.hpp, system.hpp,
│                 system_manager.hpp, thread_pool.hpp, world.hpp, archetype/
├── editor/       editor_camera_system.hpp, editor_plugin.hpp
├── events/       collision_event.hpp, entity_event.hpp, event_bus.hpp,
│                 network_event.hpp, session_event.hpp
├── input/        action_state.hpp, input_plugin.hpp, input_state.hpp,
│                 input_system.hpp, raw_input_state.hpp
├── net/          networking (opt-in); nat/ has STUN/NAT/invite-code headers
├── physics/      broad_phase.hpp, collider_component.hpp,
│                 collision_detection.hpp, physics_config.hpp,
│                 physics_plugin.hpp, physics_system.hpp,
│                 rigidbody_component.hpp
├── renderer/     asset_manager.hpp, frame_data.hpp, render_plugin.hpp,
│                 render_system.hpp, transform_matrix_cache.hpp,
│                 asset/, backend/{api/rhi,opengl,vulkan}/, batching/,
│                 component/, culling/, draw/, lod/, pass/, pipeline/, shader/
├── resources/    fog.hpp, render_settings.hpp, render_stats.hpp
├── serialization/ component_serializer.hpp, scene_serializer.hpp
├── ui/           debug_ui.hpp, frame_timings.hpp
├── utils/        logger.hpp, utils.hpp
└── window/       window.hpp, window_plugin.hpp
```

`src/componeng/` mirrors these directories; `example/src/{main,editor_main}.cpp`
and `tests/test_*.cpp` hold the apps and tests. There is no top-level
`components/`, `systems/`, or `core/window`/`core/ui` tree: window headers are
`componeng::window`, UI headers are `componeng::ui`.

---

## C++ Techniques Demonstrated

| Technique | Where Used |
|-----------|-----------|
| **Variadic Templates** | `World::registerComponents<Ts...>()`, `Query<Req...>`, `World::addComponents<Ts...>()` |
| **Fold Expressions** | Component registration `(this->registerComponent<Components>(), ...)` |
| **`std::index_sequence`** | Query iteration with compile-time tuple unpacking |
| **`std::unique_ptr`** | `Engine` owns the `World` and plugins; resources and loaded GPU objects use RAII |
| **Placement `new`** | Component construction in pre-allocated archetype memory |
| **`std::type_index`** | Runtime type-to-ID mapping in `ComponentRegistry` |
| **`std::bitset`** | Component signature tracking and archetype matching |
| **Template Metaprogramming** | Signature generation, query type resolution, exclude patterns |
| **Move Semantics** | Component forwarding with `std::forward<T>` |
| **Function-local statics** | One stable `ComponentID` index per type in `ComponentRegistry` |
| **Custom Hash Functions** | `DrawKeyHash` for batch grouping in render system |

---

## Test Coverage

CMake adds one test executable per file. The 25 default tests are:

| Area | Executables (`tests/`) |
|------|------------------------|
| ECS | `test_entity_manager`, `test_component_registry`, `test_archetype`, `test_query`, `test_world` |
| Physics | `test_collision`, `test_broad_phase` |
| Serialization | `test_serialization` |
| Rendering | `test_instance_data`, `test_transform_matrix_cache`, `test_render_pipeline`, `test_render_state_policy`, `test_shader_compiler`, `test_bundled_shaders`, `test_fake_device`, `test_culling`, `test_mesh`, `test_lod`, `test_procedural_instances`, `test_material_bindings` |
| Support | `test_math`, `test_input`, `test_utils`, `test_audio`, `test_plugins` |

With `COMPONENG_NETWORKING=ON`, `test_net`, `test_transport`, `test_net_archive`, `test_network`, `test_lan_discovery`, `test_session`, `test_object_sync`, `test_stun`, `test_nat_traversal` and `test_nat_plugin` are also built.

---

## Future Architecture Considerations

Remaining items from README.md:
- Spatial partitioning (BVH/octree) for the physics broad phase; sweep and prune is used today
- Animation system (skeletal)
- Scripting integration (Lua or custom DSL)
- Stable, public-only API for games

Already implemented: custom math, the Vulkan backend, serialization, parallel work inside systems (systems themselves run sequentially), PBR materials, and the standalone scene editor. Saving scenes from the editor is still TODO.
