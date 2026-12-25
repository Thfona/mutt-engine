cmake_minimum_required(VERSION 3.25)

project(mutt VERSION 0.2.0 LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(MUTT_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(MUTT_WARNINGS_AS_ERRORS "Treat warnings as errors, as CI does" OFF)
option(MUTT_BUILD_EDITOR "Build the editor" ON)
set(MUTT_SANITIZE "" CACHE STRING "Sanitizers to enable with GCC or Clang, such as thread or address,undefined")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# See docs/specs/mutt.md §7.2. Everything except Release is a development build.
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
  set(MUTT_DEVELOPMENT OFF)
else()
  set(MUTT_DEVELOPMENT ON)
endif()

# Players of an exported game do not have to install the C++ runtime. Every library must use the same one.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
if(MSVC AND NOT MUTT_DEVELOPMENT)
  set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
endif()

if(MUTT_BUILD_TESTS)
  enable_testing()
endif()

include(MuttCompiler)
include(MuttDependencies)
include(MuttModule)
include(MuttShaders)
include(MuttGame)

add_subdirectory(modules/basenji)
add_subdirectory(modules/beagle)
add_subdirectory(modules/newfoundland)
add_subdirectory(modules/collie)
add_subdirectory(modules/labrador)
add_subdirectory(modules/corgi)
add_subdirectory(modules/greyhound)
add_subdirectory(modules/dalmatian)
add_subdirectory(modules/boxer)
add_subdirectory(modules/vizsla)
add_subdirectory(modules/husky)
add_subdirectory(modules/dachshund)
add_subdirectory(modules/poodle)
add_subdirectory(modules/bloodhound)
add_subdirectory(modules/papillon)
add_subdirectory(modules/basset)
add_subdirectory(engine)
add_subdirectory(modules/whippet)
if(MUTT_BUILD_EDITOR)
  add_subdirectory(modules/bernard)
  add_subdirectory(modules/shepherd)
  add_subdirectory(modules/kelpie)
endif()
# mutt_add_game takes its files from here. A copy of the engine has them in one folder.
set(MUTT_GAME_FILES "${PROJECT_BINARY_DIR}/game-files")
file(COPY cmake/package/game_main.cpp.in cmake/package/editor_main.cpp.in cmake/package/mcp_main.cpp.in
  modules/whippet/src/whippet.manifest
  modules/shepherd/resources/shepherd.rc modules/shepherd/resources/shepherd.ico
  DESTINATION "${MUTT_GAME_FILES}")
if(PROJECT_IS_TOP_LEVEL)
  include(MuttInstall)
endif()
add_subdirectory(samples)
if(MUTT_BUILD_TESTS)
  add_subdirectory(modules/terrier)
endif()
