# ComponEng

![C++](https://img.shields.io/badge/C%2B%2B-23-00599C?logo=c%2B%2B&logoColor=white)
![OpenGL](https://img.shields.io/badge/OpenGL-4.6-5586A4?logo=opengl&logoColor=white)
![Vulkan](https://img.shields.io/badge/Vulkan-1.3-A41E22?logo=vulkan&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-3.25%2B-064F8C?logo=cmake&logoColor=white)
![GLFW](https://img.shields.io/badge/GLFW-3.3-20232A)
![Status](https://img.shields.io/badge/Project-Learning%20Project-6C8E5E)

An ECS-based game engine built in C++ with OpenGL 4.6 and Vulkan backends.

https://github.com/user-attachments/assets/2e074537-c737-4367-95d1-6cd4d009cc22

Other examples are featured in [ComponEx](https://www.github.com/danusan-s/ComponEx). Click the thumbnail below to view the showcase.

[![Forest Showcase](https://img.youtube.com/vi/l3jfwvJUXe4/maxresdefault.jpg)](https://youtu.be/l3jfwvJUXe4)

## Overview

ComponEng is a learning project demonstrating core game engine architecture through an **Entity-Component-System (ECS)** pattern. It features archetype-based ECS design, instanced rendering, and a debug overlay.

## Why?

A personal learning project built because existing engine documentation was overwhelming. The goal is to understand how large game engines work by building a minimal, understandable system from scratch.

## Features

- Entity-Component-System architecture with archetype-based storage
- Instanced rendering with GPU instancing
- Dynamic batching and frustum culling
- Physics system with fixed timestep and collision detection
- Audio via miniaudio
- Scene serialization to JSON
- Thread-pool and parallel-query work inside systems (systems run sequentially)
- ImGui debug overlay

## Tech Stack

- **C++23** – modern language features
- **OpenGL 4.6** – rendering backend
- **Vulkan 1.3** – rendering backend
- **GLFW** – window and input management
- **glslang** – shader compilation and reflection
- **GLAD** – OpenGL function loading
- **Dear ImGui** – debug UI
- **stb_image** – texture loading
- **miniaudio** – audio playback
- **nlohmann/json** – json lib used in scene serialization
- **CMake 3.25+** – build system
- **GLM** – only used in test now

## Dependencies

Most dependencies are vendored under `include/third_party` and `src/third_party`.
However, you will need to have the following installed on your system:
- GLM (tests only)
- GLFW 3.3
- glslang
- OpenGL 4.6 or Vulkan 1.3

## Building

```bash
git clone <repository-url>
cd ComponEng
make build
```

## Running the Example

```bash
./build/example/Demo
```

Controls: WASD to move, Space to move up, Left Shift to move down, Left Ctrl to sprint, mouse to look. Close the window to quit.

## Running the Editor

```bash
./build/example/Editor
```

Open the **Editor** tab and click **Add Cube** to place a cube in front of the
main camera. The editor runs all four system groups (PreUpdate, Simulation,
Presentation, FrameEnd); its own tools are registered in Simulation. It is a
standalone scene-composition app and does not currently save scenes.

Editor camera controls:

| Input | Action |
|-------|--------|
| Hold right mouse | Look |
| W / S | Forward / backward |
| A / D | Strafe |
| Space | Up |
| Left Ctrl | Down |
| Shift | Move faster |
| Mouse wheel | Zoom (dolly along the view direction) |
| Escape while looking | Release the cursor without closing |

The editor starts with a normal cursor and has no gameplay bindings.

## Tests

25 GoogleTest executables cover ECS, physics/collision, serialization, math,
input, rendering, audio, and plugins. Run from the build directory:

```bash
cd build
ctest --output-on-failure
```

Or run individual test executables.

## Documentation

Deeper architecture notes are in [docs/DESIGN.md](docs/DESIGN.md), and usage documentation in [docs/USER.md](docs/USER.md).

## Future Plans

- [x] Replace GLM with custom math library
- [x] Vulkan renderer backend (alongside OpenGL)
- [ ] Spatial partitioning (BVH, octree) for physics broad phase
- [x] Serialization system for saving/loading scenes
- [ ] Animation system with skeletal animation
- [ ] Scripting language integration (Lua or custom DSL)
- [x] Thread-pool and parallel-query work inside systems (systems run sequentially)
- [x] Material system with PBR shading
- [x] Standalone scene editor (basic cube placement; saving from the editor is still TODO)
- [ ] Stable API and expose only the public API for users to build games on top of ComponEng
