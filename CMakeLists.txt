cmake_minimum_required(VERSION 3.28)

project(vulkan-renderer LANGUAGES CXX)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/dependencies.cmake)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")
find_package (Vulkan REQUIRED)

set(APP_SOURCES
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
    src/vlk/instance.cpp
    src/vlk/instance.hpp
    src/vlk/memory_allocator.cpp
    src/vlk/memory_allocator.hpp
    src/vlk/physical_device.cpp
    src/vlk/physical_device.hpp
    src/vlk/pipeline.cpp
    src/vlk/pipeline.hpp
    src/vlk/queue.cpp
    src/vlk/queue.hpp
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
    src/application.cpp
    src/application.hpp
    src/main.cpp
)

add_executable(app
    CMakeLists.txt
    ${APP_SOURCES}
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/src PREFIX src FILES ${APP_SOURCES})

target_compile_features(app PRIVATE cxx_std_23)

target_include_directories(app PRIVATE
    src
    third_party/vma/include
    third_party/volk/include
)

target_link_libraries(app PRIVATE
    glm::glm
    SDL3::SDL3
    Vulkan::Headers
)

find_program(SLANGC_EXECUTABLE
    NAMES
    slangc
    slangc.exe
    REQUIRED
)

set(SHADER_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(GENERATED_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(SHADER_OUTPUT_DIR ${GENERATED_INCLUDE_DIR}/shaders)

file(MAKE_DIRECTORY ${SHADER_OUTPUT_DIR})

file(GLOB SHADER_FILES
    ${SHADER_SOURCE_DIR}/*.slang
)

set(EMBEDDED_SHADERS "")
foreach(SHADER ${SHADER_FILES})
    get_filename_component(FILE_NAME ${SHADER} NAME_WE)
    set(SPIRV_FILE ${SHADER_OUTPUT_DIR}/${FILE_NAME}.spv)
    set(HEADER_FILE ${SHADER_OUTPUT_DIR}/${FILE_NAME}.spv.hpp)

    add_custom_command(
        OUTPUT ${HEADER_FILE}
        BYPRODUCTS ${SPIRV_FILE}
        COMMAND ${SLANGC_EXECUTABLE}
            ${SHADER}
            -target spirv
            -profile spirv_1_4
            -emit-spirv-directly
            -fvk-use-entrypoint-name -entry vert_main -entry frag_main
            -o ${SPIRV_FILE}
        COMMAND ${CMAKE_COMMAND}
            -DINPUT=${SPIRV_FILE}
            -DOUTPUT=${HEADER_FILE}
            -DSYMBOL=${FILE_NAME}_spv
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spirv.cmake
        DEPENDS ${SHADER} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spirv.cmake
        COMMENT "Compiling and embedding shader ${FILE_NAME}"
        VERBATIM
    )

    list(APPEND EMBEDDED_SHADERS ${HEADER_FILE})
endforeach()

target_sources(app PRIVATE ${EMBEDDED_SHADERS})
source_group(generated FILES ${EMBEDDED_SHADERS})
target_include_directories(app PRIVATE ${GENERATED_INCLUDE_DIR})
