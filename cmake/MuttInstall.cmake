# `cmake --install` makes a copy of the engine for the CMake projects of games. See docs/specs/mutt.md §7.4.
#
# The three build types can share one copy. Development is what most people use, so it has the short paths.

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(mutt_variant "/debug")
elseif(MUTT_DEVELOPMENT)
  set(mutt_variant "")
else()
  set(mutt_variant "/release")
endif()

set(mutt_package_cmake "lib/cmake/Mutt")
set(mutt_package_share "share/mutt")

# Libraries that a game links, and what they need themselves. Targets that only matter while the engine is built are
# wrapped in $<BUILD_INTERFACE:...> where they are linked.
set(mutt_package_targets
  mutt_basenji mutt_beagle mutt_newfoundland mutt_collie mutt_labrador mutt_corgi mutt_greyhound mutt_dalmatian
  mutt_boxer mutt_vizsla mutt_husky mutt_dachshund mutt_poodle mutt_papillon mutt_basset mutt_engine mutt_whippet
  mutt_lua box2d SDL3-static SDL3_Headers mutt_sdl3_ttf mutt_harfbuzz freetype mutt_sdl3_mixer)
set(mutt_package_programs whippet)
if(MUTT_BUILD_EDITOR)
  list(APPEND mutt_package_targets mutt_shepherd mutt_shepherd_ui mutt_imgui)
  list(APPEND mutt_package_programs shepherd)
endif()

# mutt_whippet becomes mutt::whippet, as in this project.
foreach(target IN LISTS mutt_package_targets)
  if(target MATCHES "^mutt_(.+)$")
    set_target_properties(${target} PROPERTIES EXPORT_NAME "${CMAKE_MATCH_1}")
  endif()
  get_target_property(type ${target} TYPE)
  if(NOT type STREQUAL "INTERFACE_LIBRARY")
    # The symbols of development builds are inside the libraries, because a separate file would be missing.
    install(TARGETS ${target} EXPORT MuttTargets ARCHIVE DESTINATION "lib${mutt_variant}")
  else()
    install(TARGETS ${target} EXPORT MuttTargets)
  endif()
  get_target_property(folder ${target} SOURCE_DIR)
  if(target MATCHES "^mutt_" AND IS_DIRECTORY "${folder}/include")
    install(DIRECTORY "${folder}/include/" DESTINATION include)
    target_include_directories(${target} INTERFACE "$<INSTALL_INTERFACE:include>")
  endif()
endforeach()
install(EXPORT MuttTargets NAMESPACE mutt:: DESTINATION "${mutt_package_cmake}")
install(TARGETS ${mutt_package_programs} RUNTIME DESTINATION "bin${mutt_variant}")

include(CMakePackageConfigHelpers)
configure_file(cmake/package/MuttConfig.cmake.in "${PROJECT_BINARY_DIR}/package/MuttConfig.cmake" @ONLY)
# Before version 1.0, every minor version can change the API.
write_basic_package_version_file("${PROJECT_BINARY_DIR}/package/MuttConfigVersion.cmake"
  COMPATIBILITY SameMinorVersion)
install(FILES
  "${PROJECT_BINARY_DIR}/package/MuttConfig.cmake"
  "${PROJECT_BINARY_DIR}/package/MuttConfigVersion.cmake"
  cmake/MuttGame.cmake
  DESTINATION "${mutt_package_cmake}")

install(FILES cmake/package/game_main.cpp.in cmake/package/editor_main.cpp.in modules/whippet/src/whippet.manifest
  DESTINATION "${mutt_package_share}")
if(MUTT_BUILD_EDITOR)
  install(FILES modules/shepherd/resources/shepherd.rc modules/shepherd/resources/shepherd.ico
    DESTINATION "${mutt_package_share}")
  # For the editor modules of games. This is the only third-party library whose headers are in the copy.
  install(FILES "${imgui_SOURCE_DIR}/imgui.h" "${imgui_SOURCE_DIR}/imconfig.h" "${imgui_SOURCE_DIR}/imgui_internal.h"
    "${imgui_SOURCE_DIR}/imstb_rectpack.h" "${imgui_SOURCE_DIR}/imstb_textedit.h" "${imgui_SOURCE_DIR}/imstb_truetype.h"
    "${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.h" modules/shepherd/ui/imgui_settings.h
    DESTINATION include/imgui)
  target_include_directories(mutt_imgui INTERFACE "$<INSTALL_INTERFACE:include/imgui>")
  install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME dear-imgui.txt)
endif()
install(FILES LICENSE DESTINATION licenses RENAME mutt.txt)
install(FILES "${sdl3_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME sdl3.txt)
install(FILES "${sdl3_ttf_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME sdl3-ttf.txt)
install(FILES "${sdl3_mixer_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME sdl3-mixer.txt)
install(FILES "${freetype_SOURCE_DIR}/docs/FTL.TXT" DESTINATION licenses RENAME freetype.txt)
install(FILES "${MUTT_HARFBUZZ_FOLDER}/COPYING" DESTINATION licenses RENAME harfbuzz.txt)
install(FILES modules/dalmatian/resources/OFL.txt DESTINATION licenses RENAME anta-font.txt)
install(FILES "${box2d_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME box2d.txt)
install(FILES "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT" DESTINATION licenses RENAME nlohmann-json.txt)
install(FILES "${lua_SOURCE_DIR}/doc/readme.html" DESTINATION licenses RENAME lua.html)
