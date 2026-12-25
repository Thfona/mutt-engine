# All editing logic, without a user interface, so that tests can make real edits. See docs/specs/shepherd.md §1.
mutt_add_module(shepherd
  SOURCES
    src/asset_commands.cpp
    src/asset_data.cpp
    src/canvas_tools.cpp
    src/command.cpp
    src/document.cpp
    src/editor_module.cpp
    src/export_job.cpp
    src/game_platform.cpp
    src/history.cpp
    src/inspection.cpp
    src/log_view.cpp
    src/object_commands.cpp
    src/play_session.cpp
    src/prefab_commands.cpp
    src/preferences.cpp
    src/project_files.cpp
    src/project_settings.cpp
    src/recovery.cpp
    src/scene_objects.cpp
    src/scene_queries.cpp
    src/selection.cpp
    src/statistic_rows.cpp
    src/tile_tools.cpp
    src/tiled_import.cpp
    src/transform_tool.cpp
  DEPENDS engine bernard)

# Dear ImGui is a set of source files, and its settings are in ui/imgui_settings.h.
function(mutt_add_imgui target)
  add_library(${target} STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp")
  target_include_directories(${target} SYSTEM PUBLIC
    "$<BUILD_INTERFACE:${imgui_SOURCE_DIR}>" "$<BUILD_INTERFACE:${imgui_SOURCE_DIR}/backends>")
  target_include_directories(${target} PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/ui>")
  target_compile_definitions(${target} PUBLIC IMGUI_USER_CONFIG="imgui_settings.h" ${ARGN})
  target_link_libraries(${target} PUBLIC mutt_basenji SDL3::SDL3)
  target_compile_features(${target} PUBLIC cxx_std_20)
  set_target_properties(${target} PROPERTIES FOLDER third-party)
  if(MSVC)
    target_compile_options(${target} PRIVATE /w /utf-8)
  else()
    target_compile_options(${target} PRIVATE -w)
  endif()
endfunction()

# The program carries its font, which games share, and its icon, so it needs no files beside it. The three programs below share one copy of the
# headers, which a target of their own makes, so that they are not made three times at once.
mutt_embed_file("${PROJECT_SOURCE_DIR}/modules/dalmatian/resources/Anta-Regular.ttf" interface_font MUTT_INTERFACE_FONT_HEADER)
mutt_embed_file(resources/icon.png window_icon MUTT_WINDOW_ICON_HEADER)
add_custom_target(mutt_shepherd_resources DEPENDS "${MUTT_INTERFACE_FONT_HEADER}" "${MUTT_WINDOW_ICON_HEADER}")

# The panels. They only show state and send commands.
set(MUTT_SHEPHERD_UI_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/animation_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/asset_preview.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/assets_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/editor.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/export_window.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/game_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/gui.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/hierarchy_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/inspector_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/log_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/property_controls.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/scene_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/sdl_gui.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/session.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/settings_windows.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/start_screen.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/states_editor.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/strings_window.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/stats_panel.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/ui/tiles_panel.cpp")

mutt_add_imgui(mutt_imgui)
add_library(mutt::imgui ALIAS mutt_imgui)
add_library(mutt_shepherd_ui STATIC ui/run_editor.cpp ${MUTT_SHEPHERD_UI_SOURCES})
target_link_libraries(mutt_shepherd_ui
  PUBLIC mutt_shepherd
  PRIVATE
    mutt_imgui
    $<BUILD_INTERFACE:mutt_compiler>
    $<BUILD_INTERFACE:mutt_newfoundland_interop>
    $<BUILD_INTERFACE:mutt_dalmatian_interop>)
add_library(mutt::shepherd_ui ALIAS mutt_shepherd_ui)
target_include_directories(mutt_shepherd_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/resources")
add_dependencies(mutt_shepherd_ui mutt_shepherd_resources)
set_target_properties(mutt_shepherd_ui PROPERTIES FOLDER modules)

add_executable(shepherd app/main.cpp)
if(WIN32)
  target_sources(shepherd PRIVATE ../whippet/src/whippet.manifest resources/shepherd.rc)
  set_source_files_properties(resources/shepherd.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/shepherd.ico")
endif()
target_link_libraries(shepherd PRIVATE mutt_shepherd_ui mutt_compiler)
mutt_hide_console(shepherd)

# "Mutt" at the top of the build folder, and of a copy of the engine, opens the editor.
if(WIN32)
  add_executable(mutt_launcher WIN32 launcher/main.cpp ../whippet/src/whippet.manifest resources/shepherd.rc)
  target_link_libraries(mutt_launcher PRIVATE mutt_compiler)
  # The files of the C++ runtime are in "bin", where this program would not find them.
  set_target_properties(mutt_launcher PROPERTIES OUTPUT_NAME Mutt FOLDER modules
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
else()
  add_custom_command(TARGET shepherd POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E create_symlink modules/shepherd/shepherd "${PROJECT_BINARY_DIR}/Mutt" VERBATIM)
endif()

if(MUTT_BUILD_TESTS)
  mutt_add_tests(shepherd
    SOURCES
      tests/asset_command_tests.cpp
      tests/asset_data_tests.cpp
      tests/canvas_tool_tests.cpp
      tests/document_tests.cpp
      tests/history_tests.cpp
      tests/play_tests.cpp
      tests/prefab_tests.cpp
      tests/log_view_tests.cpp
      tests/inspection_tests.cpp
      tests/object_command_tests.cpp
      tests/preferences_tests.cpp
      tests/project_file_tests.cpp
      tests/project_settings_tests.cpp
      tests/recovery_tests.cpp
      tests/sample_project_tests.cpp
      tests/scene_query_tests.cpp
      tests/statistic_tests.cpp
      tests/tile_tool_tests.cpp
      tests/tiled_import_tests.cpp
      tests/transform_tool_tests.cpp
      tests/undo_tests.cpp
    LIBRARIES mutt_terrier)
  target_compile_definitions(mutt_shepherd_tests PRIVATE MUTT_SAMPLES_FOLDER="${PROJECT_SOURCE_DIR}/samples"
    MUTT_ENGINE_FONT="${PROJECT_SOURCE_DIR}/modules/dalmatian/resources/Anta-Regular.ttf")
  # Imports the maps of a sample again after they were changed in Tiled. Review the change like code.
  add_custom_target(mutt_update_samples
    COMMAND "${CMAKE_COMMAND}" -E env MUTT_UPDATE_SAMPLES=1
      $<TARGET_FILE:mutt_shepherd_tests> "the maps of Night Watch are what the import makes of their files from Tiled"
    USES_TERMINAL)
endif()

if(MUTT_BUILD_TESTS)
  # The panels again, with a Dear ImGui that tells the tests where every control is.
  mutt_add_imgui(mutt_imgui_testing IMGUI_ENABLE_TEST_ENGINE)
  mutt_add_tests(shepherd TARGET mutt_shepherd_ui_tests
    SOURCES
      tests/ui_driver.cpp
      tests/ui_asset_tests.cpp
      tests/ui_canvas_tests.cpp
      tests/ui_control_tests.cpp
      tests/ui_export_tests.cpp
      tests/ui_media_tests.cpp
      tests/ui_prefab_tests.cpp
      tests/ui_tile_tests.cpp
      tests/ui_tests.cpp
      ${MUTT_SHEPHERD_UI_SOURCES}
    LIBRARIES mutt_terrier mutt_imgui_testing mutt_newfoundland_interop mutt_dalmatian_interop)
  mutt_add_tests(shepherd TARGET mutt_shepherd_picture_tests
    SOURCES
      tests/ui_driver.cpp
      tests/tutorial_tests.cpp
      tests/ui_picture_tests.cpp
      ${MUTT_SHEPHERD_UI_SOURCES}
    LIBRARIES mutt_terrier mutt_imgui_testing mutt_newfoundland_interop mutt_dalmatian_interop
    LABELS gpu)
  foreach(target mutt_shepherd_ui_tests mutt_shepherd_picture_tests)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/resources")
    add_dependencies(${target} mutt_shepherd_resources)
  endforeach()
  add_dependencies(mutt_shepherd_ui_tests whippet)
  add_dependencies(mutt_shepherd_picture_tests whippet)
  target_compile_definitions(mutt_shepherd_ui_tests PRIVATE
    MUTT_WHIPPET="$<TARGET_FILE:whippet>"
    MUTT_ENGINE_FONT="${PROJECT_SOURCE_DIR}/modules/dalmatian/resources/Anta-Regular.ttf")
  target_compile_definitions(mutt_shepherd_picture_tests PRIVATE
    MUTT_WHIPPET="$<TARGET_FILE:whippet>"
    MUTT_ENGINE_FONT="${PROJECT_SOURCE_DIR}/modules/dalmatian/resources/Anta-Regular.ttf"
    MUTT_TUTORIAL_FOLDER="${PROJECT_SOURCE_DIR}/docs/wiki/tutorial"
    MUTT_OUTPUT_FOLDER="${CMAKE_BINARY_DIR}/test-output")
endif()
