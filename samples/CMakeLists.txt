# Release builds read the asset index of a project instead of its folder, so it is made here
# (docs/specs/labrador.md §2.1).
add_custom_target(mutt_sample_index ALL
  COMMAND whippet --project "${CMAKE_CURRENT_SOURCE_DIR}/platformer" --build-index --log-level warning
  COMMENT "Indexing the assets of the samples"
  VERBATIM)
set_target_properties(mutt_sample_index PROPERTIES FOLDER samples)

if(MUTT_BUILD_TESTS)
  add_test(NAME "samples: the platformer runs for 600 frames"
    COMMAND whippet --project "${CMAKE_CURRENT_SOURCE_DIR}/platformer" --headless --frames 600)
  set_tests_properties("samples: the platformer runs for 600 frames" PROPERTIES
    LABELS "samples;whippet"
    FAIL_REGULAR_EXPRESSION " (WARNING|ERROR) ")
endif()
