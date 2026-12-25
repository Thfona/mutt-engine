# Release builds read the asset index of a project instead of its folder, so it is made here
# (docs/specs/labrador.md §2.1).
function(mutt_add_sample name program folder)
  add_custom_target(${name}_index ALL
    COMMAND ${program} --project "${CMAKE_CURRENT_SOURCE_DIR}/${folder}" --build-index --log-level warning
    COMMENT "Indexing the assets of ${folder}"
    VERBATIM)
  set_target_properties(${name}_index PROPERTIES FOLDER samples)
  if(MUTT_BUILD_TESTS)
    add_test(NAME "samples: ${name} runs for 600 frames"
      COMMAND ${program} --project "${CMAKE_CURRENT_SOURCE_DIR}/${folder}" --headless --frames 600)
    set_tests_properties("samples: ${name} runs for 600 frames" PROPERTIES
      LABELS "samples;whippet"
      FAIL_REGULAR_EXPRESSION " (WARNING|ERROR) ")
  endif()
endfunction()

mutt_add_sample(platformer whippet platformer)
mutt_add_sample(platformer_editor whippet platformer_editor)
mutt_add_sample(good_boy whippet good_boy)
mutt_add_sample(night_watch whippet night_watch)

# A game with its own C++ module (NFR-002). It uses only public headers.
add_subdirectory(cpp_module)
target_link_libraries(spinner PRIVATE mutt_compiler)
if(TARGET spinner_editor)
  target_link_libraries(spinner_editor PRIVATE mutt_compiler)
  set_target_properties(spinner_editor cpp_module_editor PROPERTIES FOLDER samples)
endif()
if(TARGET cpp_module_mcp)
  set_target_properties(cpp_module_mcp PROPERTIES FOLDER samples)
  if(TARGET mutt_kelpie_tests)
    add_dependencies(mutt_kelpie_tests cpp_module_mcp)
    target_compile_definitions(mutt_kelpie_tests PRIVATE CPP_MODULE_MCP="$<TARGET_FILE:cpp_module_mcp>")
  endif()
endif()
set_target_properties(spinner cpp_module PROPERTIES FOLDER samples)
mutt_add_sample(cpp_module cpp_module cpp_module/game)
if(MUTT_BUILD_TESTS)
  add_test(NAME "samples: a C++ component is used from Lua"
    COMMAND cpp_module --project "${CMAKE_CURRENT_SOURCE_DIR}/cpp_module/game" --headless --frames 600)
  set_tests_properties("samples: a C++ component is used from Lua" PROPERTIES
    LABELS "samples;whippet"
    PASS_REGULAR_EXPRESSION "full turns: 3")
endif()

# The same sample again, as a project of its own that only has an installed copy of the engine.
if(MUTT_BUILD_TESTS AND PROJECT_IS_TOP_LEVEL AND NOT MUTT_SANITIZE)
  set(package "${PROJECT_BINARY_DIR}/package-test")
  set(source "${CMAKE_CURRENT_SOURCE_DIR}/cpp_module")
  set(opens_editor OFF)
  if(MUTT_BUILD_EDITOR AND MUTT_DEVELOPMENT AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(opens_editor ON)
  endif()
  add_test(NAME "package: the engine is installed" COMMAND "${CMAKE_COMMAND}"
    -DBUILD=${PROJECT_BINARY_DIR} -DSOURCE=${PROJECT_SOURCE_DIR} -DPACKAGE=${package}
    -DOPENS_EDITOR=${opens_editor}
    -P "${PROJECT_SOURCE_DIR}/cmake/package/install_test.cmake")
  add_test(NAME "package: a game of its own finds the engine" COMMAND "${CMAKE_COMMAND}"
    -S "${source}" -B "${package}/game" -G "${CMAKE_GENERATOR}"
    "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}" "-DCMAKE_PREFIX_PATH=${package}/engine"
    "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
    "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}" "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}")
  add_test(NAME "package: a game of its own is built"
    COMMAND "${CMAKE_COMMAND}" --build "${package}/game" --parallel 4)
  add_test(NAME "package: a game of its own runs"
    COMMAND "${package}/game/cpp_module" --project "${source}/game" --headless --frames 600)
  set(names "package: the engine is installed" "package: a game of its own finds the engine"
    "package: a game of its own is built" "package: a game of its own runs")
  if(MUTT_BUILD_EDITOR)
    # Without a display it can only show how it is used, but that needs the whole program.
    add_test(NAME "package: a game of its own has an editor" COMMAND "${package}/game/cpp_module_editor" --help)
    list(APPEND names "package: a game of its own has an editor")
    set_tests_properties("package: a game of its own has an editor" PROPERTIES
      PASS_REGULAR_EXPRESSION "usage:" FIXTURES_REQUIRED mutt_game)
    add_test(NAME "package: a game of its own has a program for assistants"
      COMMAND "${package}/game/cpp_module_mcp" --help)
    list(APPEND names "package: a game of its own has a program for assistants")
    set_tests_properties("package: a game of its own has a program for assistants" PROPERTIES
      PASS_REGULAR_EXPRESSION "usage:" FIXTURES_REQUIRED mutt_game)
  endif()
  set_tests_properties(${names} PROPERTIES LABELS package)
  set_tests_properties("package: the engine is installed" PROPERTIES FIXTURES_SETUP mutt_package)
  set_tests_properties("package: a game of its own finds the engine" PROPERTIES
    FIXTURES_REQUIRED mutt_package FIXTURES_SETUP mutt_configured)
  set_tests_properties("package: a game of its own is built" PROPERTIES
    FIXTURES_REQUIRED mutt_configured FIXTURES_SETUP mutt_game PROCESSORS 4)
  set_tests_properties("package: a game of its own runs" PROPERTIES
    FIXTURES_REQUIRED mutt_game PASS_REGULAR_EXPRESSION "full turns: 3")
endif()
