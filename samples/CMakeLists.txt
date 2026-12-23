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

# A game with its own C++ module (NFR-002). It uses only public headers.
add_executable(cpp_module cpp_module/src/main.cpp cpp_module/src/spinner.cpp)
target_link_libraries(cpp_module PRIVATE mutt_whippet mutt_compiler)
set_target_properties(cpp_module PROPERTIES FOLDER samples)
mutt_add_sample(cpp_module cpp_module cpp_module/game)
if(MUTT_BUILD_TESTS)
  add_test(NAME "samples: a C++ component is used from Lua"
    COMMAND cpp_module --project "${CMAKE_CURRENT_SOURCE_DIR}/cpp_module/game" --headless --frames 600)
  set_tests_properties("samples: a C++ component is used from Lua" PROPERTIES
    LABELS "samples;whippet"
    PASS_REGULAR_EXPRESSION "full turns: 3")
endif()
