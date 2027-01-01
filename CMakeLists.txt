cmake_minimum_required(VERSION 3.28)

project(vulkan-renderer LANGUAGES CXX)

option(VKR_BUILD_SAMPLES "Build vulkan-renderer samples" ${PROJECT_IS_TOP_LEVEL})

if(PROJECT_IS_TOP_LEVEL)
    set_property(GLOBAL PROPERTY USE_FOLDERS ON)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    if(CMAKE_GENERATOR MATCHES "^Visual Studio" AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)
    endif()
endif()

include(FetchContent)

if(NOT TARGET glm::glm)
    block()
        set(CMAKE_FOLDER third_party)
        set(GLM_BUILD_LIBRARY OFF)
        FetchContent_Declare(
            glm
            EXCLUDE_FROM_ALL
            GIT_REPOSITORY "https://github.com/g-truc/glm.git"
            GIT_TAG "1.0.3"
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(glm)
    endblock()
endif()

if(NOT TARGET volk::volk_headers)
    block()
        set(CMAKE_FOLDER third_party)
        set(VOLK_HEADERS_ONLY ON)
        set(VOLK_PULL_IN_VULKAN OFF)
        FetchContent_Declare(
            volk
            EXCLUDE_FROM_ALL
            GIT_REPOSITORY "https://github.com/zeux/volk.git"
            GIT_TAG "vulkan-sdk-1.4.341.0"
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(volk)
    endblock()
endif()

if(NOT TARGET GPUOpen::VulkanMemoryAllocator)
    block()
        set(CMAKE_FOLDER third_party)
        FetchContent_Declare(
            VulkanMemoryAllocator
            EXCLUDE_FROM_ALL
            GIT_REPOSITORY "https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git"
            GIT_TAG "v3.4.0"
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(VulkanMemoryAllocator)
    endblock()
endif()

find_package(Vulkan REQUIRED)

set(PUBLIC_HEADERS
    include/vkr/renderer.hpp
    include/vkr/window_handle.hpp
)

set(PRIVATE_SOURCES
    src/utils/non_copyable.hpp
    src/vlk/buffer.cpp
    src/vlk/buffer.hpp
    src/vlk/command_buffer.cpp
    src/vlk/command_buffer.hpp
    src/vlk/command_pool.cpp
    src/vlk/command_pool.hpp
    src/vlk/descriptor_pool.cpp
    src/vlk/descriptor_pool.hpp
    src/vlk/descriptor_set_layout.cpp
    src/vlk/descriptor_set_layout.hpp
    src/vlk/device.cpp
    src/vlk/device.hpp
    src/vlk/fence.cpp
    src/vlk/fence.hpp
    src/vlk/image.cpp
    src/vlk/image.hpp
    src/vlk/image_view.cpp
    src/vlk/image_view.hpp
    src/vlk/instance.cpp
    src/vlk/instance.hpp
    src/vlk/memory_allocator.cpp
    src/vlk/memory_allocator.hpp
    src/vlk/physical_device.cpp
    src/vlk/physical_device.hpp
    src/vlk/pipeline.cpp
    src/vlk/pipeline.hpp
    src/vlk/pipeline_layout.cpp
    src/vlk/pipeline_layout.hpp
    src/vlk/queue.cpp
    src/vlk/queue.hpp
    src/vlk/sampler.cpp
    src/vlk/sampler.hpp
    src/vlk/semaphore.cpp
    src/vlk/semaphore.hpp
    src/vlk/shader_module.cpp
    src/vlk/shader_module.hpp
    src/vlk/surface.cpp
    src/vlk/surface.hpp
    src/vlk/swapchain.cpp
    src/vlk/swapchain.hpp
    src/vlk/vlk.hpp
    src/vlk/vma.cpp
    src/vlk/vma.hpp
    src/vlk/volk.cpp
    src/renderer.cpp
)

if(WIN32)
    list(APPEND PRIVATE_SOURCES src/vlk/surface_win32.cpp)
endif()

add_library(vulkan-renderer STATIC
    ${PUBLIC_HEADERS}
    ${PRIVATE_SOURCES}
)
add_library(vulkan-renderer::vulkan-renderer ALIAS vulkan-renderer)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${PUBLIC_HEADERS} ${PRIVATE_SOURCES})

target_compile_features(vulkan-renderer
    PUBLIC cxx_std_20
    PRIVATE cxx_std_23
)

target_include_directories(vulkan-renderer
    PUBLIC
        include
    PRIVATE
        src
)

target_link_libraries(vulkan-renderer
    PUBLIC
        glm::glm
    PRIVATE
        Vulkan::Headers
        volk::volk_headers
        GPUOpen::VulkanMemoryAllocator
)

if(WIN32)
    # vulkan.h includes windows.h for this platform: keep it small and free of min and max macros.
    target_compile_definitions(vulkan-renderer PRIVATE VK_USE_PLATFORM_WIN32_KHR WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

find_program(SLANGC_EXECUTABLE
    NAMES
    slangc
    slangc.exe
    HINTS
    "$ENV{VULKAN_SDK}/Bin"
    "$ENV{VULKAN_SDK}/bin"
    REQUIRED
)

set(SHADER_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
# Modules imported by the shaders. They have no entry points, so they are not compiled on their own.
set(SHADER_MODULE_DIR ${SHADER_SOURCE_DIR}/modules)
set(GENERATED_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(SHADER_OUTPUT_DIR ${GENERATED_INCLUDE_DIR}/shaders)

file(MAKE_DIRECTORY ${SHADER_OUTPUT_DIR})

set(SHADER_FILES
    ${SHADER_SOURCE_DIR}/bloom_downsample.slang
    ${SHADER_SOURCE_DIR}/bloom_upsample.slang
    ${SHADER_SOURCE_DIR}/opaque.slang
    ${SHADER_SOURCE_DIR}/shadow.slang
    ${SHADER_SOURCE_DIR}/sky.slang
    ${SHADER_SOURCE_DIR}/tonemap.slang
)

set(EMBEDDED_SHADERS "")
foreach(SHADER ${SHADER_FILES})
    get_filename_component(FILE_NAME ${SHADER} NAME_WE)
    set(SPIRV_FILE ${SHADER_OUTPUT_DIR}/${FILE_NAME}.spv)
    set(HEADER_FILE ${SHADER_OUTPUT_DIR}/${FILE_NAME}.spv.hpp)
    set(DEPENDENCY_FILE ${SHADER_OUTPUT_DIR}/${FILE_NAME}.spv.d)

    add_custom_command(
        OUTPUT ${HEADER_FILE}
        BYPRODUCTS ${SPIRV_FILE}
        COMMAND ${SLANGC_EXECUTABLE}
            ${SHADER}
            -I ${SHADER_MODULE_DIR}
            -target spirv
            -profile spirv_1_4
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -o ${SPIRV_FILE}
            -depfile ${DEPENDENCY_FILE}
        COMMAND ${CMAKE_COMMAND}
            -DINPUT=${SPIRV_FILE}
            -DOUTPUT=${HEADER_FILE}
            -DSYMBOL=${FILE_NAME}_spv
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spirv.cmake
        DEPENDS ${SHADER} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spirv.cmake
        DEPFILE ${DEPENDENCY_FILE}
        COMMENT "Compiling and embedding shader ${FILE_NAME}"
        VERBATIM
    )

    list(APPEND EMBEDDED_SHADERS ${HEADER_FILE})
endforeach()

target_sources(vulkan-renderer PRIVATE ${EMBEDDED_SHADERS})
source_group(generated FILES ${EMBEDDED_SHADERS})
target_include_directories(vulkan-renderer PRIVATE ${GENERATED_INCLUDE_DIR})

if(VKR_BUILD_SAMPLES)
    enable_testing()
    add_subdirectory(samples)
endif()
