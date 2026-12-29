# The SDL the samples use, shared by samples/CMakeLists.txt and prepare_sdl3.cmake.
set(VKR_SDL3_VERSION 3.4.22)
set(VKR_SDL3_REPOSITORY "https://github.com/libsdl-org/SDL.git")

set(VKR_SDL3_OPTIONS SDL_SHARED=ON SDL_STATIC=OFF)
# The samples use SDL only for windows and events; the renderer creates its own Vulkan surface.
foreach(unused AUDIO GPU RENDER CAMERA JOYSTICK HAPTIC HIDAPI POWER SENSOR DIALOG TRAY OPENGL OPENGLES VULKAN TEST_LIBRARY)
    list(APPEND VKR_SDL3_OPTIONS SDL_${unused}=OFF)
endforeach()
