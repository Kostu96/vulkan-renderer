include(FetchContent)

if(NOT TARGET SDL3::SDL3)
    set(SDL_SHARED ON)
    set(SDL_STATIC OFF)
    FetchContent_Declare(
        SDL3
        EXCLUDE_FROM_ALL
        GIT_REPOSITORY "https://github.com/libsdl-org/SDL.git"
        GIT_TAG "release-3.4.0"
        FIND_PACKAGE_ARGS 3.4.0
    )
    FetchContent_MakeAvailable(SDL3)
endif()

add_library(samples-common STATIC
    common/sample.hpp
    common/sample_main.cpp
    common/sdl_window.cpp
    common/sdl_window.hpp
)
target_compile_features(samples-common PUBLIC cxx_std_23)
target_include_directories(samples-common PUBLIC common)
target_link_libraries(samples-common PUBLIC
    vulkan-renderer::vulkan-renderer
    SDL3::SDL3
)
set_target_properties(samples-common PROPERTIES FOLDER samples)

function(add_sample name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE samples-common)
    set_target_properties(${name} PROPERTIES FOLDER samples)
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${name}> $<TARGET_FILE_DIR:${name}>
        COMMAND_EXPAND_LISTS
    )
endfunction()

add_sample(cube cube/main.cpp)
add_sample(materials materials/main.cpp)
