# Fetches third-party libraries. Only modules allowed by docs/specs/mutt.md §1.1 may link them.

include(FetchContent)
include(MuttPins)

set(FETCHCONTENT_QUIET ON)

# --- SDL3 ---
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sdl3 URL "${MUTT_SDL3_URL}" URL_HASH "${MUTT_SDL3_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF SYSTEM)
FetchContent_MakeAvailable(sdl3)

# --- nlohmann/json ---
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json URL "${MUTT_JSON_URL}" URL_HASH "${MUTT_JSON_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF SYSTEM)
FetchContent_MakeAvailable(nlohmann_json)

# --- Box2D ---
FetchContent_Declare(box2d URL "${MUTT_BOX2D_URL}" URL_HASH "${MUTT_BOX2D_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF SYSTEM)
FetchContent_MakeAvailable(box2d)
# cmake/MuttInstall.cmake installs what games need, without the headers and the package of Box2D itself.
set_property(DIRECTORY "${box2d_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL ON)
if(MSVC AND CMAKE_C_COMPILER_VERSION VERSION_LESS 19.39)
  set_property(SOURCE "${box2d_SOURCE_DIR}/src/dynamic_tree.c" TARGET_DIRECTORY box2d APPEND
    PROPERTY COMPILE_OPTIONS "/FI${CMAKE_CURRENT_LIST_DIR}/box2d_msvc_compat.h")
endif()

# --- Lua ---
# It has no CMake project. It is compiled as C++, so that its errors are exceptions (DEC-034).
FetchContent_Declare(lua URL "${MUTT_LUA_URL}" URL_HASH "${MUTT_LUA_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF)
FetchContent_MakeAvailable(lua)
file(GLOB MUTT_LUA_SOURCES CONFIGURE_DEPENDS "${lua_SOURCE_DIR}/src/*.c")
# The command-line programs, and the libraries that scripts cannot use.
list(FILTER MUTT_LUA_SOURCES EXCLUDE REGEX "/(lua|luac|linit|liolib|ldblib|loadlib)\\.c$")
set_source_files_properties(${MUTT_LUA_SOURCES} PROPERTIES LANGUAGE CXX)
add_library(mutt_lua STATIC ${MUTT_LUA_SOURCES})
target_include_directories(mutt_lua SYSTEM PUBLIC "$<BUILD_INTERFACE:${lua_SOURCE_DIR}/src>")
target_compile_features(mutt_lua PRIVATE cxx_std_20)
if(MSVC)
  target_compile_options(mutt_lua PRIVATE /w /EHsc)
else()
  target_compile_options(mutt_lua PRIVATE -w)
endif()

# --- Dear ImGui ---
# It has no CMake project. modules/shepherd compiles it.
if(MUTT_BUILD_EDITOR)
  FetchContent_Declare(imgui URL "${MUTT_IMGUI_URL}" URL_HASH "${MUTT_IMGUI_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF)
  FetchContent_MakeAvailable(imgui)
endif()

# --- Catch2 ---
if(MUTT_BUILD_TESTS)
  set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(catch2 URL "${MUTT_CATCH2_URL}" URL_HASH "${MUTT_CATCH2_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF SYSTEM)
  FetchContent_MakeAvailable(catch2)
  list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
  include(Catch)
endif()
