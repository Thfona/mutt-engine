# Builds the shadercross command-line tool on its own. See docs/specs/mutt.md §7.1.
cmake_minimum_required(VERSION 3.25)
project(mutt_shadercross LANGUAGES C CXX)

include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/../MuttPins.cmake")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# SDL is only used for files and memory here, so everything else is turned off.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
foreach(part AUDIO VIDEO GPU RENDER CAMERA JOYSTICK HAPTIC HIDAPI POWER SENSOR DIALOG TRAY)
  set(SDL_${part} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(sdl3 URL "${MUTT_SDL3_URL}" URL_HASH "${MUTT_SDL3_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF)
FetchContent_MakeAvailable(sdl3)

find_package(Git REQUIRED)

FetchContent_Declare(shadercross
  GIT_REPOSITORY "${MUTT_SHADERCROSS_REPOSITORY}"
  GIT_TAG "${MUTT_SHADERCROSS_COMMIT}"
  GIT_SUBMODULES ""
  SOURCE_SUBDIR not-added-automatically)
FetchContent_MakeAvailable(shadercross)

# Only SPIRV-Cross is needed from the submodules, because DXC is prebuilt. It is fetched on its own, at the commit that
# the submodule records, because some of its paths are too long for Git's default settings on Windows, and those
# settings cannot be changed for a submodule.
execute_process(COMMAND "${GIT_EXECUTABLE}" ls-tree HEAD external/SPIRV-Cross
  WORKING_DIRECTORY "${shadercross_SOURCE_DIR}" OUTPUT_VARIABLE entry COMMAND_ERROR_IS_FATAL ANY)
if(NOT entry MATCHES "commit ([0-9a-f]+)")
  message(FATAL_ERROR "SDL_shadercross does not record a SPIRV-Cross commit")
endif()
FetchContent_Declare(spirv_cross
  GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
  GIT_TAG "${CMAKE_MATCH_1}"
  GIT_CONFIG core.longpaths=true
  SOURCE_SUBDIR not-added-automatically)
FetchContent_MakeAvailable(spirv_cross)

set(dxc_root "${shadercross_SOURCE_DIR}/external/DirectXShaderCompiler-binaries")
if(NOT EXISTS "${dxc_root}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -DCMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}
      -P "${shadercross_SOURCE_DIR}/build-scripts/download-prebuilt-DirectXShaderCompiler.cmake"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    COMMAND_ERROR_IS_FATAL ANY)
endif()

set(SPIRV_CROSS_CLI OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SKIP_INSTALL ON CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SHARED OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_STATIC ON CACHE BOOL "" FORCE)
add_subdirectory("${spirv_cross_SOURCE_DIR}" spirv-cross-build EXCLUDE_FROM_ALL)
# shadercross looks for this name before it searches for an installed package.
add_library(spirv_cross_c ALIAS spirv-cross-c)
# shadercross exports its own library, which requires the libraries it links to be exported as well.
export(TARGETS spirv-cross-c spirv-cross-core spirv-cross-glsl spirv-cross-hlsl spirv-cross-msl spirv-cross-cpp
  spirv-cross-reflect FILE "${CMAKE_BINARY_DIR}/spirv-cross-targets.cmake")

set(SDLSHADERCROSS_VENDORED OFF CACHE BOOL "" FORCE)
set(SDLSHADERCROSS_SPIRVCROSS_SHARED OFF CACHE BOOL "" FORCE)
set(SDLSHADERCROSS_SHARED OFF CACHE BOOL "" FORCE)
set(SDLSHADERCROSS_STATIC ON CACHE BOOL "" FORCE)
set(SDLSHADERCROSS_CLI ON CACHE BOOL "" FORCE)
set(SDLSHADERCROSS_CLI_STATIC ON CACHE BOOL "" FORCE)
set(SDLSHADERCROSS_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${shadercross_SOURCE_DIR}" shadercross-build)

if(MSVC)
  # The editor has no console, so Windows would open one each time that it compiles a shader.
  target_link_options(shadercross PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
endif()

if(WIN32)
  file(GLOB dxc_dlls "${dxc_root}/windows/bin/x64/*.dll")
  file(COPY ${dxc_dlls} DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
else()
  # The program and its libraries stay in one folder, so that the folder can be cached on its own.
  file(COPY "${dxc_root}/linux/lib/libdxcompiler.so" "${dxc_root}/linux/lib/libdxil.so"
    DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
  set_target_properties(shadercross PROPERTIES BUILD_RPATH "$ORIGIN")
endif()
