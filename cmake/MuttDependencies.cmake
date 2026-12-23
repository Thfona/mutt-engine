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

# --- SDL_ttf, with FreeType and HarfBuzz ---
# SDL_ttf's own CMake project would look for the other two on the system. The optional libraries of FreeType are for
# compressed and coloured fonts only.
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON)
FetchContent_Declare(freetype URL "${MUTT_FREETYPE_URL}" URL_HASH "${MUTT_FREETYPE_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF
  SYSTEM)
FetchContent_MakeAvailable(freetype)
unset(SKIP_INSTALL_ALL)

# Most of the archive is test data, some with paths that are too long for Windows.
FetchContent_Declare(harfbuzz URL "${MUTT_HARFBUZZ_URL}" URL_HASH "${MUTT_HARFBUZZ_HASH}" DOWNLOAD_NAME harfbuzz.tar.gz
  DOWNLOAD_NO_EXTRACT ON)
FetchContent_MakeAvailable(harfbuzz)
set(MUTT_HARFBUZZ_FOLDER "${harfbuzz_BINARY_DIR}/harfbuzz-564bf9818a18709776856533829c0c04950773d6")
if(NOT EXISTS "${MUTT_HARFBUZZ_FOLDER}/COPYING" OR NOT EXISTS "${MUTT_HARFBUZZ_FOLDER}/src/harfbuzz.cc")
  file(ARCHIVE_EXTRACT INPUT "${harfbuzz_SOURCE_DIR}/harfbuzz.tar.gz" DESTINATION "${harfbuzz_BINARY_DIR}"
    PATTERNS "*/src/*.cc" "*/src/*.hh" "*/src/*.h" "*/COPYING")
endif()
add_library(mutt_harfbuzz STATIC "${MUTT_HARFBUZZ_FOLDER}/src/harfbuzz.cc")
target_include_directories(mutt_harfbuzz SYSTEM PUBLIC "$<BUILD_INTERFACE:${MUTT_HARFBUZZ_FOLDER}/src>")
target_compile_definitions(mutt_harfbuzz PRIVATE HAVE_FREETYPE=1)
target_link_libraries(mutt_harfbuzz PUBLIC freetype)

FetchContent_Declare(sdl3_ttf URL "${MUTT_SDL3_TTF_URL}" URL_HASH "${MUTT_SDL3_TTF_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP OFF
  SOURCE_SUBDIR no-cmake-project)
FetchContent_MakeAvailable(sdl3_ttf)
add_library(mutt_sdl3_ttf STATIC
  "${sdl3_ttf_SOURCE_DIR}/src/SDL_hashtable.c"
  "${sdl3_ttf_SOURCE_DIR}/src/SDL_hashtable_ttf.c"
  "${sdl3_ttf_SOURCE_DIR}/src/SDL_gpu_textengine.c"
  "${sdl3_ttf_SOURCE_DIR}/src/SDL_renderer_textengine.c"
  "${sdl3_ttf_SOURCE_DIR}/src/SDL_surface_textengine.c"
  "${sdl3_ttf_SOURCE_DIR}/src/SDL_ttf.c")
target_include_directories(mutt_sdl3_ttf SYSTEM PUBLIC "$<BUILD_INTERFACE:${sdl3_ttf_SOURCE_DIR}/include>")
target_compile_definitions(mutt_sdl3_ttf PRIVATE TTF_USE_HARFBUZZ=1
  BUILD_SDL SDL_BUILD_MAJOR_VERSION=3 SDL_BUILD_MINOR_VERSION=2 SDL_BUILD_MICRO_VERSION=2)
target_link_libraries(mutt_sdl3_ttf PUBLIC SDL3::SDL3 PRIVATE mutt_harfbuzz freetype)
foreach(target freetype mutt_harfbuzz mutt_sdl3_ttf)
  set_target_properties(${target} PROPERTIES FOLDER third-party)
  if(MSVC)
    target_compile_options(${target} PRIVATE /w /utf-8 /bigobj)
  else()
    target_compile_options(${target} PRIVATE -w)
  endif()
endforeach()

# --- SDL_mixer ---
# Only with its own readers for WAV and Ogg Vorbis (DEC-049). The others are always part of it.
FetchContent_Declare(sdl3_mixer URL "${MUTT_SDL3_MIXER_URL}" URL_HASH "${MUTT_SDL3_MIXER_HASH}"
  DOWNLOAD_EXTRACT_TIMESTAMP OFF SOURCE_SUBDIR no-cmake-project)
FetchContent_MakeAvailable(sdl3_mixer)
add_library(mutt_sdl3_mixer STATIC
  "${sdl3_mixer_SOURCE_DIR}/src/SDL_mixer.c"
  "${sdl3_mixer_SOURCE_DIR}/src/SDL_mixer_metadata_tags.c"
  "${sdl3_mixer_SOURCE_DIR}/src/SDL_mixer_spatialization.c"
  "${sdl3_mixer_SOURCE_DIR}/src/decoder_raw.c"
  "${sdl3_mixer_SOURCE_DIR}/src/decoder_sinewave.c"
  "${sdl3_mixer_SOURCE_DIR}/src/decoder_stb_vorbis.c"
  "${sdl3_mixer_SOURCE_DIR}/src/decoder_wav.c")
target_include_directories(mutt_sdl3_mixer
  SYSTEM PUBLIC "$<BUILD_INTERFACE:${sdl3_mixer_SOURCE_DIR}/include>"
  PRIVATE "${sdl3_mixer_SOURCE_DIR}/src")
target_compile_definitions(mutt_sdl3_mixer PRIVATE DECODER_WAV DECODER_OGGVORBIS_STB
  BUILD_SDL SDL_BUILD_MAJOR_VERSION=3 SDL_BUILD_MINOR_VERSION=2 SDL_BUILD_MICRO_VERSION=6)
target_link_libraries(mutt_sdl3_mixer PUBLIC SDL3::SDL3)
set_target_properties(mutt_sdl3_mixer PROPERTIES FOLDER third-party)
if(MSVC)
  target_compile_options(mutt_sdl3_mixer PRIVATE /w /utf-8)
else()
  target_compile_options(mutt_sdl3_mixer PRIVATE -w)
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

  # --- Fonts for tests ---
  FetchContent_Declare(noto_sans URL "${MUTT_NOTO_SANS_URL}" URL_HASH "${MUTT_NOTO_SANS_HASH}" DOWNLOAD_NO_EXTRACT ON)
  FetchContent_Declare(noto_sans_jp URL "${MUTT_NOTO_SANS_JP_URL}" URL_HASH "${MUTT_NOTO_SANS_JP_HASH}"
    DOWNLOAD_NO_EXTRACT ON)
  FetchContent_MakeAvailable(noto_sans noto_sans_jp)
  set(MUTT_TEST_FONT_DEFINITIONS
    MUTT_NOTO_SANS="${noto_sans_SOURCE_DIR}/NotoSans-Regular.ttf"
    MUTT_NOTO_SANS_JP="${noto_sans_jp_SOURCE_DIR}/NotoSansJP-Regular.otf")
endif()
