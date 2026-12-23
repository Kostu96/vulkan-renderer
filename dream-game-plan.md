# Dream game: high-level plan

Started 2026-12-23. Working title: TBD (repo name not chosen yet).

## Vision

A virtual world full of gameplay based on my own interests:

- Driving, with vehicles detailed enough to feel like My Summer Car: mods, damage, wear. Tractor size and power affect how it drives and what it can pull and operate.
- Farming with machinery and implements.
- Fixing and maintaining cars and machinery.
- Activities: races and similar events.
- Collecting C64 games and playing them on an in-game C64 that you can buy.
- Survival mechanics, mostly as money and time sinks.
- Timeline: starts around 1970 and runs to an endgame technology era. Cars, parts and computers unlock as time progresses.

Art style: 3D with GGX shading, similar to Dirt Town / Motor Town. Mostly flat per-part materials and few textures.

## Tech stack

| Area | Choice |
|---|---|
| Language / build | C++23 (the renderer's public headers need only C++20), plain CMake + CMakePresets (no Conan). Build in `build/`. Presets don't pin a generator or VS version |
| Graphics | Vulkan through my own `vulkan-renderer` (submodule) |
| Platform | SDL3: window, input, audio |
| Physics | Jolt |
| Assets | Blender → glTF, loaded with fastgltf. Per-part data comes from Blender custom properties (glTF `extras`), e.g. `collider=convex`, `wheel=FL`, `mass=…`, `part=carburetor` |
| Shaders | Slang (slangc from the Vulkan SDK) |
| C64 | My own emulator from `retro-emulators` (submodule) |

The way each dependency is pulled in is decided one by one. Proposed, not yet confirmed:

- SDL3 3.4.0, glm 1.0.3, Jolt 5.5.0 and fastgltf: CMake FetchContent with pinned tags.
- volk and VMA: stay bundled in vulkan-renderer.
- Vulkan headers and slangc: from the Vulkan SDK.

## Repository layout

```
<game>/                      new repo
├─ external/vulkan-renderer  git submodule (portfolio repo; all renderer work happens there)
├─ external/retro-emulators  git submodule (added at the C64 milestone)
├─ src/                      game code only
└─ assets/                   the game's own assets
```

- `vulkan-renderer` and `retro-emulators` stay standalone projects. The game is just one of their clients.
- The renderer knows nothing about SDL or file formats. SDL glue and glTF loading live separately in the renderer's samples and in the game.
- The game's glTF loader also reads `extras` (gameplay data). The renderer only receives meshes and materials.

## Engine-side scope policy

ECS, Lua scripting, debug UI (ImGui), editor tooling, logging and profiling are added only when a concrete need comes up and their form is agreed. The design leaves room for them; they are not built up front. For example, the renderer takes a flat draw list (no scene graph), and has an "extra pass" hook for later ImGui or debug lines.

## Reuse map

| Source | Reuse | Leave behind |
|---|---|---|
| vulkan-renderer | CMake setup, SDL3 callback main, `vlk/` RAII wrappers (refined, not replaced with Vulkan-Hpp), volk + VMA, Slang pipeline | Tutorial-style `Application` |
| game_prototype | Jolt bootstrap and layers, rigid body and shape builder, vehicle controller wrapper, glTF part-tagging idea, fixed-timestep loop, EnTT component layout (as reference) | OpenGL renderer, glw, Phong shaders, hardcoded input |
| just-game-engine (GitHub only) | Ideas: editor panels, YAML serialization, logging, Lua binding approach | 2D GL renderer, GLFW, Box2D |
| retro-emulators | `cpu6502` (tested), C64 ROMs in `retro-extras/builtin_roms/c64c` | The C64 core is a stub: no VIC-II, SID or CIA timers, no loading. It needs a CMake-only build path (no Conan) before it can be a submodule |
| Existing assets | Prototyping only: F100 1967 glb (diy-farmer), TE20 tractor and car parts (blender-projects), cgtrader cars (check the licence) | The game gets its own assets |

## Milestones

1. **M0: renderer refactor** (in vulkan-renderer). See `m0-renderer-refactor.md`. Done; see "Status" below.
2. **Game repo bootstrap.** Presets, renderer submodule, SDL3 window rendering through the renderer.
3. **M1: renderer features.** Target: F100 and TE20 on a ground plane. Work on branch `m1-shading`, one commit per step:
   1. Vertex normals and a directional sun (Lambert + constant ambient). Committed (`fcd370a`), pushed.
   2. Materials (`create_material`, base color only) in a device-local storage buffer. Per-draw data (`model`, material index) in a per-frame host-visible storage buffer, selected in the shader by the instance index (`firstInstance` = draw index). No push constants. Committed (`5f992f6`), pushed. Follow-up: `shaderDrawParameters` is still enabled on the device but no shader needs it.
   3. GGX specular (Cook-Torrance), adding `roughness` and `metallic` to `Material`.
   4. HDR target (RGBA16F), exposure and tonemapping into the sRGB swapchain. Exposure can follow the time of day instead of being measured from the image.
   5. Stylized procedural sky: zenith/horizon gradient, sun disk and glow, with sky, sun and ambient colors taken from art-directed palettes keyed by sun elevation (and blended per season). Ambient is a hemisphere light (sky color above, ground color below) from the same palette. Day/night and seasons come from the sun direction the game passes in. Stars, moon and clouds later.
   6. Shadow maps for the sun.
   7. glTF loading with fastgltf (samples and the game). Textures and samplers when an asset needs them.
4. **M2: physics.** Port the Jolt setup from game_prototype, Jolt debug drawing, heightfield terrain colliders.
5. **M3: vehicle sandbox.** Jolt wheeled vehicle with real torque curves, clutch, gearing and tire friction, then a custom drivetrain (engine → clutch → gearbox → differentials) so swaps and part condition matter. Demos: drag strip, skid pad, hill climb, sled pull test with a hitch joint.
6. **M4: farm machinery.** Trailers and 3-point linkage joints, power take-off, implement soil drag.
7. **Later:** parts, damage and wear, economy, the timeline and its unlocks, races, the C64 (emulator core development plus a CMake-only build in retro-emulators), survival systems.

## Notes and decisions

- Vulkan-Hpp was considered and rejected. The existing wrappers are kept: faster compiles, better as a portfolio, full control over destruction timing.
- vk-bootstrap was considered and skipped. Setup code is written by hand, since it's both a one-time cost and portfolio material.
- The renderer's public API is Vulkan-free and exposes glm.
- Window surface: the app passes a native window handle and the renderer creates the surface. The platform is chosen at compile time with `#if`, so each platform only compiles its own code. Windows: a plain struct (`hinstance`, `hwnd`), implemented. Linux: Wayland/X11 variant chosen at runtime, later. macOS is out of scope.
- Namespaces: `vkr` is the public API, `vlk` the private Vulkan wrappers. Keep both.
- `RendererDesc::enable_validation` defaults to false and every client sets it explicitly (the samples turn it on in Debug).
- Projection: the renderer builds it, with reverse-Z and an infinite far plane, taking the aspect ratio from the swapchain. The client's `Camera` gives only `view`, `vertical_fov_radians` and `near_plane`. Render distance will come from culling, streaming and LOD, not from a far plane.
- Color: shaders output linear values, and the swapchain uses an `*_SRGB` format to encode them. Future tonemapping writes linear values into the same sRGB target.
- The README stays at one sentence plus the CI badge.
- The renderer is built the Vulkan way, not as a port of game_prototype's OpenGL renderer. The prototype's shaders (Phong/Blinn-Phong, many lights, cubemap skybox) are a reference only.
- Sky: procedural, driven by the day/night cycle and the seasons. No cubemap skybox. The game computes the sun (and later moon) direction from date, time and latitude. The renderer turns it into sky color, sun color at the ground and ambient light.
- Look: low/medium poly and stylized. The sky has to be convincing and match that style, not physically accurate, so prefer art-directable approaches over physically based atmosphere models.
- World space is right-handed with Z up, matching Blender. This is a fixed renderer convention, stated in `renderer.hpp`.

## Status (end of the 2026-12-23 session)

### vulkan-renderer (github.com/Kostu96/vulkan-renderer)

- `main` has the M0 refactor (PR #3, merged by rebase).
- `m0-spinning-cube` is merged: 3D vertex positions, the projection built in the renderer, a reverse-Z depth buffer, the `cube` sample, and removal of the `quad` sample.
- `image-view-raii` is merged: a `vlk::ImageView` RAII wrapper, `Image` made movable, and the swapchain keeps its views as `ImageView`.
- M0 is complete: the refactor, the bug fixes and the spinning cube. The local clone is on a clean `main` with no leftover branches.

What the renderer looks like now:

- **Public API** (`include/vkr/`):
  - `Renderer(RendererDesc{app_name, window, extent, enable_validation})`
  - `resize(uvec2)`
  - `create_mesh(span<Vertex>, span<uint32_t>)`, which returns a `MeshHandle`
  - `render(FrameDesc{camera, span<Draw>})`, where `Draw` is `{mesh, transform}`
  - `Vertex` is `{vec3 position, vec3 color}`
- **Internals** (`src/renderer.cpp`, `Renderer::Impl`):
  - Vulkan 1.3 features: dynamic rendering and synchronization2.
  - 2 frames in flight, 3 swapchain images.
  - A per-frame uniform buffer holds `view_projection`; a push constant holds the per-draw model matrix.
  - One `D32_SFLOAT` depth image, recreated with the swapchain.
  - Mesh uploads go through staging buffers and wait for idle. Fine for now; batch them when needed.
- **`vlk/` wrappers:**
  - buffer, command buffer and pool, descriptor pool and set layout
  - device, physical device, queue, instance
  - fence, semaphore
  - image and image view, memory allocator (VMA), pipeline, shader module
  - surface (with `surface_win32.cpp`), swapchain (owns its recreation and its per-image `render_finished` semaphores)
- **Shaders:** Slang in `shaders/`. slangc runs at build time, and `cmake/embed_spirv.cmake` turns the SPIR-V into a header, `build/generated/shaders/<name>.spv.hpp`, which holds `vkr::shaders::<name>_spv`.
- **Samples:**
  - `samples/common` holds the SDL window helpers: `create_window`, `get_window_handle`, `get_window_extent`.
  - `add_sample()` copies runtime DLLs such as SDL3.dll next to the exe.
  - Only `samples/cube` exists now.
- **Dependencies:**
  - glm 1.0.3 and SDL3 3.4.0 come via FetchContent, each guarded by `if(NOT TARGET ...)` so a parent project can provide its own.
  - volk and VMA are bundled in `third_party/`.
  - The Vulkan headers and slangc come from the Vulkan SDK (1.4.341.1 is installed, including the Khronos validation layer).
- **CI:** `.github/workflows/ci.yml`, job `verify` on `windows-latest`. It installs the Vulkan SDK, then builds Debug and Release through the presets. It doesn't run the samples.

### Known limitations to keep in mind for M1

- Back-face culling is always on, with counter-clockwise front faces (as seen after the projection's Y flip). Meshes must be wound counter-clockwise from outside.
- There is a single pipeline with fixed vertex attributes (position and color) and a single descriptor set layout (one uniform buffer). Textures and materials will need descriptor layout and pipeline changes.
- The depth store op is `DONT_CARE`. Change it to `STORE` if a later pass reads depth.
- The sample's SDL callback boilerplate lives in `samples/cube/main.cpp`. When a second sample appears, decide whether to move it into `samples-common`.

### Open decisions

- The game's name and repo name.
- Confirming the dependency pull-in choices above.
- Order: the plan has the game repo bootstrap before M1. Confirm whether M1 renderer features come first or the bootstrap does.

## Working agreement

- Work step by step. The user reviews every change before ANY commit. Show the diff, explain it, propose a commit message, then wait.
- Explain fixes and new Vulkan concepts in depth (what was wrong and why, what the alternatives were). The user wrote the original code by hand and wants to learn from the changes.
- Commits: `git commit -s` signed off as Kostu96, with no AI attribution. One logical change per commit.
- This plan file lives on the `internal` branch of vulkan-renderer, as `dream-game-plan.md` at the repo root. The working copy is `C:/Users/kmisiak/myplace/github/dream-game-plan.md`. After every edit, commit it to `internal` and push; this is standing permission, no review needed. Commit with git plumbing (`hash-object`, a temporary index, `commit-tree`, `update-ref`) so the checkout and any work in progress are not touched. Keep `internal` up to date by merging `main` into it when needed, which avoids force pushes.
- The user opens and merges PRs on GitHub. `dt gh` is logged in as the work account, so it can read PRs and CI runs but cannot create PRs in Kostu96 repos.
- Git over SSH to personal GitHub: run `source ~/.bashrc;` before network git commands (it loads the shared ssh-agent; the passphrase is asked through a GUI prompt).
- Working files use CRLF (`core.autocrlf=true`): multi-line sed or perl edits fail, so use an editor-style edit for those.
- How changes were verified (the PowerShell helper scripts were in `%TEMP%\vkr-test` and may be gone; easy to recreate):
  - Debug and Release builds with no warnings.
  - A window resize and minimise test: start the exe with stderr redirected to a log; `MoveWindow` through several sizes, minimise, restore, close. Expect 0 validation lines in the log.
  - Screenshots of the client area through `System.Drawing` `CopyFromScreen`, checked by eye or by pixel values.
  - To prove a feature works, temporarily break it (for example set the depth compare to `ALWAYS`), take the same screenshot, then restore the code.
