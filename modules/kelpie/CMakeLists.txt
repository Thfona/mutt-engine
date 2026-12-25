# Access for AI assistants. See docs/specs/kelpie.md.

# The documentation is a part of the program, so that it always fits the version.
set(headers)
set(includes)
set(pages)
file(GLOB files CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/docs/wiki/manual/*.md"
  "${PROJECT_SOURCE_DIR}/docs/wiki/reference/*.md")
list(SORT files)
foreach(page IN LISTS files)
  get_filename_component(name "${page}" NAME_WE)
  if(name STREQUAL "README")
    set(name manual)
  endif()
  mutt_embed_file("${page}" "page_${name}" header)
  list(APPEND headers "${header}")
  string(APPEND includes "#include \"page_${name}.h\"\n")
  string(APPEND pages "    {\"${name}\", textOf(page_${name})},\n")
endforeach()
configure_file(src/documentation_pages.h.in "${CMAKE_CURRENT_BINARY_DIR}/resources/documentation_pages.h" @ONLY)

mutt_add_module(kelpie
  SOURCES
    src/changing_tools.cpp
    src/describe.cpp
    src/documentation.cpp
    src/learning_tools.cpp
    src/looking_tools.cpp
    src/runner.cpp
    src/running_game.cpp
    src/running_tools.cpp
    src/server.cpp
    src/steps.cpp
    src/tool.cpp
    src/tools.cpp
    src/workspace.cpp
    ${headers}
  DEPENDS shepherd)
target_include_directories(mutt_kelpie PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/resources")
target_compile_definitions(mutt_kelpie PRIVATE MUTT_VERSION="${PROJECT_VERSION}")

add_executable(mutt_mcp app/main.cpp)
if(WIN32)
  # With it, arguments arrive as UTF-8.
  target_sources(mutt_mcp PRIVATE ../whippet/src/whippet.manifest)
endif()
target_link_libraries(mutt_mcp PRIVATE mutt_kelpie mutt_compiler)

mutt_add_tests(kelpie
  SOURCES
    tests/changing_tests.cpp
    tests/documentation_tests.cpp
    tests/level_tests.cpp
    tests/program_tests.cpp
    tests/running_tests.cpp
    tests/server_tests.cpp
    tests/tool_tests.cpp
  LIBRARIES SDL3::SDL3)
if(MUTT_BUILD_TESTS)
  add_dependencies(mutt_kelpie_tests mutt_mcp)
  target_compile_definitions(mutt_kelpie_tests PRIVATE
    MUTT_MCP="$<TARGET_FILE:mutt_mcp>"
    MUTT_SAMPLES_FOLDER="${PROJECT_SOURCE_DIR}/samples")
endif()
