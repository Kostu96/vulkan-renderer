include(FetchContent)

if(NOT TARGET SDL3::SDL3)
    block()
        set(CMAKE_FOLDER third_party)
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
            GIT_SHALLOW TRUE
            FIND_PACKAGE_ARGS 3.4.0
        )
        FetchContent_MakeAvailable(SDL3)
    endblock()
endif()

add_library(samples-common STATIC
    common/image_file.cpp
    common/image_file.hpp
    common/meshes.cpp
    common/meshes.hpp
    common/sample.hpp
    common/sample_main.cpp
    common/sdl_window.cpp
    common/sdl_window.hpp
    common/utf8_path.hpp
)
target_compile_features(samples-common PUBLIC cxx_std_23)
target_include_directories(samples-common PUBLIC common)
target_link_libraries(samples-common PUBLIC
    vulkan-renderer::vulkan-renderer
    SDL3::SDL3
)
set_target_properties(samples-common PROPERTIES FOLDER samples)

# A sample's test <name>-<n> renders frame n in a window this size and compares it with
# <name>/reference-<n>.png. The update-<name>-references target rewrites one sample's images,
# update-references all of them.
set(SAMPLE_CAPTURE_SIZE --width 1200 --height 900)
# Frames rendered before the captured one; earlier frames are skipped. Three frames cycle through both
# frames in flight and all swapchain images.
set(SAMPLE_WARMUP_FRAMES 3)
# Fails a test on validation and performance messages, printed as "[VKR][<types> | <severity>]: ...".
# General messages come from the loader and describe the machine's Vulkan setup, such as stale layer
# registrations left by other programs, so they are printed but do not fail a test.
set(VULKAN_MESSAGE_FAILURE_REGEX "\\[VKR\\]\\[[A-Za-z+]*(Validation|Performance)")
add_custom_target(update-references)
set_target_properties(update-references PROPERTIES FOLDER samples)

# add_sample(<name> SOURCES <file>... [TEST_FRAMES <n>...]) adds one test per frame count, 60 by default.
function(add_sample name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;TEST_FRAMES")
    if(NOT arg_TEST_FRAMES)
        set(arg_TEST_FRAMES 60)
    endif()

    add_executable(${name} ${arg_SOURCES})
    target_link_libraries(${name} PRIVATE samples-common)
    set_target_properties(${name} PROPERTIES FOLDER samples)
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${name}> $<TARGET_FILE_DIR:${name}>
        COMMAND_EXPAND_LISTS
    )

    set(update_commands "")
    foreach(frames IN LISTS arg_TEST_FRAMES)
        set(test ${name}-${frames})
        set(capture_args ${SAMPLE_CAPTURE_SIZE} --frames ${frames} --warmup-frames ${SAMPLE_WARMUP_FRAMES})
        set(reference ${CMAKE_CURRENT_SOURCE_DIR}/${name}/reference-${frames}.png)
        add_test(NAME ${test}
            COMMAND ${name} ${capture_args}
                    --screenshot ${CMAKE_CURRENT_BINARY_DIR}/test-output/$<CONFIG>/${test}.png
                    --compare ${reference}
        )
        set_tests_properties(${test} PROPERTIES FAIL_REGULAR_EXPRESSION ${VULKAN_MESSAGE_FAILURE_REGEX})

        list(APPEND update_commands COMMAND ${name} ${capture_args} --screenshot ${reference})
    endforeach()

    add_custom_target(update-${name}-references ${update_commands} VERBATIM)
    set_target_properties(update-${name}-references PROPERTIES FOLDER samples)
    add_dependencies(update-references update-${name}-references)
endfunction()

# Frame n shows the orbiting cube at n - 1 degrees: in front of, beside and partly behind the spinning cube.
add_sample(cube SOURCES cube/main.cpp TEST_FRAMES 46 136 256)
add_sample(materials SOURCES materials/main.cpp)
# Frame n shows the clock at 04:00 plus n - 1 minutes: night, twilight, sunrise, golden hour and noon.
add_sample(sky SOURCES sky/main.cpp TEST_FRAMES 1 101 131 170 481)
# The farmyard scene shared by the shadows_* samples.
add_library(samples-farmyard STATIC
    farmyard/farmyard.cpp
    farmyard/farmyard.hpp
)
target_include_directories(samples-farmyard PUBLIC farmyard)
target_link_libraries(samples-farmyard PUBLIC samples-common)
set_target_properties(samples-farmyard PROPERTIES FOLDER samples)

# Frame n shows the sun swinging from 50 degrees (n = 1) down to 10 degrees (n = 301); the far fence posts
# lie beyond the shadow distance.
add_sample(shadows_day SOURCES shadows_day/main.cpp TEST_FRAMES 1 151 226 301)
target_link_libraries(shadows_day PRIVATE samples-farmyard)
# Frame 1 shows the vehicle at the east end of its drive, its beams reaching the sphere and the fence;
# frame 241 at the west end, its beams close on the fence.
add_sample(shadows_night SOURCES shadows_night/main.cpp TEST_FRAMES 1 241)
target_link_libraries(shadows_night PRIVATE samples-farmyard)
