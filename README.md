# Vulkan 3D Renderer
[![GHActions](https://github.com/Kostu96/vulkan-renderer/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Kostu96/vulkan-renderer/actions/workflows/ci.yml)

A C++ Vulkan renderer library with a platform-agnostic, Vulkan-free public API, plus SDL3-based sample apps.

## Requirements

- Windows
- CMake 3.28 or newer
- A C++23 compiler, such as Visual Studio 2022 or newer
- The [Vulkan SDK](https://vulkan.lunarg.com/sdk/home), with the `VULKAN_SDK` environment variable set.
- Git

## Building

```sh
# Optional: build SDL3 once into build/sdl3.
cmake -P cmake/prepare_sdl3.cmake

cmake --preset default
cmake --build --preset debug      # or: --preset release
```

## Running the samples

```sh
build/samples/Release/cube.exe
build/samples/Release/shadows_day.exe --width 1920 --height 1080 --msaa 8 --shadow-map-size 4096
```

| Sample | Shows |
| --- | --- |
| `cube` | Two cubes with painted and metallic materials |
| `materials` | Rows of plastic and metal spheres from smooth to rough |
| `sky` | A day of sun and sky, from night through sunrise to noon |
| `shadows_day` | A farmyard with sun shadows |
| `shadows_night` | The farmyard at night, lit by a vehicle's headlights |

Options: `--width <n>`, `--height <n>`, `--sky-gradient cubic|square-root|linear`, `--shadow-map-size <n>`,
`--msaa <n>` (1 turns it off), and `--frames <n>` to quit after n frames.

## Running the tests

```sh
ctest --preset debug      # or: --preset release
ctest --preset debug -R cube
```

To regenerate the references for the tests:

```sh
cmake --build --preset release --target update-references             # every sample
cmake --build --preset release --target update-cube-references        # one sample
```

A sample can also capture a single frame on its own:

```sh
build/samples/Release/cube.exe --frames 46 --screenshot cube.png
build/samples/Release/cube.exe --frames 46 --compare samples/cube/reference-46.png
```

## Using the renderer in your application

### Adding it to your build

Add the repository with `add_subdirectory` or `FetchContent` and link `vulkan-renderer::vulkan-renderer`.

```cmake
include(FetchContent)
FetchContent_Declare(
    vulkan-renderer
    GIT_REPOSITORY "https://github.com/Kostu96/vulkan-renderer.git"
    GIT_TAG main
)
FetchContent_MakeAvailable(vulkan-renderer)

target_link_libraries(my_app PRIVATE vulkan-renderer::vulkan-renderer)
```
