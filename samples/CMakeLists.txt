include(FetchContent)

if(NOT TARGET SDL3::SDL3)
    set(SDL_SHARED ON)
    set(SDL_STATIC OFF)
    # The samples use SDL only for windows and events; the renderer creates its own Vulkan surface.
    foreach(unused AUDIO GPU RENDER CAMERA JOYSTICK HAPTIC HIDAPI POWER SENSOR DIALOG TRAY OPENGL OPENGLES VULKAN TEST_LIBRARY)
        set(SDL_${unused} OFF)
    endforeach()
    FetchContent_Declare(
        SDL3
        EXCLUDE_FROM_ALL
        GIT_REPOSITORY "https://github.com/libsdl-org/SDL.git"
        GIT_TAG "release-3.4.22"
        FIND_PACKAGE_ARGS 3.4.0
    )
    FetchContent_MakeAvailable(SDL3)
endif()

FetchContent_Declare(
    stb
    URL "https://github.com/nothings/stb/archive/21866938dc8288aec83f31bb02e655a0d3847cd7.tar.gz"
    URL_HASH SHA256=53acae7521c3456309e5ca44a738819040e2c458b1a8e808d2950abbea5e146c
)
FetchContent_MakeAvailable(stb)

add_library(samples-common STATIC
    common/image_file.cpp
    common/image_file.hpp
    common/sample.hpp
    common/sample_main.cpp
    common/sdl_window.cpp
    common/sdl_window.hpp
)
target_compile_features(samples-common PUBLIC cxx_std_23)
target_include_directories(samples-common
    PUBLIC
        common
    PRIVATE
        ${stb_SOURCE_DIR}
)
target_link_libraries(samples-common PUBLIC
    vulkan-renderer::vulkan-renderer
    SDL3::SDL3
)
set_target_properties(samples-common PROPERTIES FOLDER samples)

# Each sample's test renders this many frames in a window this size and compares the last frame with
# <name>/reference.png. The update-references target rewrites those images.
set(SAMPLE_CAPTURE_ARGS --width 800 --height 600 --frames 60)
add_custom_target(update-references)
set_target_properties(update-references PROPERTIES FOLDER samples)

function(add_sample name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE samples-common)
    set_target_properties(${name} PROPERTIES FOLDER samples)
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${name}> $<TARGET_FILE_DIR:${name}>
        COMMAND_EXPAND_LISTS
    )

    set(reference ${CMAKE_CURRENT_SOURCE_DIR}/${name}/reference.png)
    add_test(NAME ${name}
        COMMAND ${name} ${SAMPLE_CAPTURE_ARGS}
                --screenshot ${CMAKE_CURRENT_BINARY_DIR}/test-output/$<CONFIG>/${name}.png
                --compare ${reference}
    )
    set_tests_properties(${name} PROPERTIES FAIL_REGULAR_EXPRESSION "Vulkan debug callback")

    add_custom_target(update-${name}-reference
        COMMAND ${name} ${SAMPLE_CAPTURE_ARGS} --screenshot ${reference}
        VERBATIM
    )
    set_target_properties(update-${name}-reference PROPERTIES FOLDER samples)
    add_dependencies(update-references update-${name}-reference)
endfunction()

add_sample(cube cube/main.cpp)
add_sample(materials materials/main.cpp)
