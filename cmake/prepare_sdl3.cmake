# Usage: cmake -P cmake/prepare_sdl3.cmake
# Builds the samples' SDL in Release only and installs it into build/sdl3, where the default configure
# preset finds it. SDL has a C API that frees its own memory, so Debug builds use the Release DLL too.
# Without it, the samples build SDL from source in each configuration.
include(${CMAKE_CURRENT_LIST_DIR}/sdl3.cmake)

set(root ${CMAKE_CURRENT_LIST_DIR}/..)
cmake_path(NORMAL_PATH root)
set(install_dir ${root}/build/sdl3)
set(work_dir ${root}/build/sdl3-prepare)

find_package(Git REQUIRED)

file(REMOVE_RECURSE ${install_dir} ${work_dir})
execute_process(
    COMMAND ${GIT_EXECUTABLE} -c advice.detachedHead=false clone --depth 1 --branch release-${VKR_SDL3_VERSION}
            ${VKR_SDL3_REPOSITORY} ${work_dir}/src
    COMMAND_ERROR_IS_FATAL ANY
)
list(TRANSFORM VKR_SDL3_OPTIONS PREPEND -D OUTPUT_VARIABLE option_args)
execute_process(
    COMMAND ${CMAKE_COMMAND} -S ${work_dir}/src -B ${work_dir}/build ${option_args} -DCMAKE_INSTALL_PREFIX=${install_dir}
    COMMAND_ERROR_IS_FATAL ANY
)
execute_process(COMMAND ${CMAKE_COMMAND} --build ${work_dir}/build --config Release --parallel COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} --install ${work_dir}/build --config Release COMMAND_ERROR_IS_FATAL ANY)
file(REMOVE_RECURSE ${work_dir})
