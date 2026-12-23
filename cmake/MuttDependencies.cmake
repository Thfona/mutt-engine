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

# --- Catch2 ---
if(MUTT_BUILD_TESTS)
  set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(catch2 URL "${MUTT_CATCH2_URL}" URL_HASH "${MUTT_CATCH2_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF SYSTEM)
  FetchContent_MakeAvailable(catch2)
  list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
  include(Catch)
endif()
