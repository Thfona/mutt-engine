add_library(mutt_terrier STATIC
  src/callback_recorder.cpp
  src/headless_engine.cpp
  src/lua_reference.cpp)
target_include_directories(mutt_terrier PUBLIC include)
target_link_libraries(mutt_terrier PUBLIC mutt_engine PRIVATE mutt_compiler)
set_target_properties(mutt_terrier PROPERTIES FOLDER tests)

mutt_add_tests(terrier
  SOURCES
    tests/diagnostics_tests.cpp
    tests/gameplay_tests.cpp
    tests/good_boy_tests.cpp
    tests/lifecycle_tests.cpp
    tests/lua_reference_tests.cpp
    tests/manual_tests.cpp
    tests/night_watch_tests.cpp
    tests/script_api_tests.cpp
    tests/sample_tests.cpp
    tests/view_from_above_tests.cpp)
target_compile_definitions(mutt_terrier_tests PRIVATE
  MUTT_SOURCE_FOLDER="${PROJECT_SOURCE_DIR}"
  MUTT_MANUAL_FOLDER="${PROJECT_SOURCE_DIR}/docs/wiki/manual" MUTT_MODULES_FOLDER="${PROJECT_SOURCE_DIR}/modules"
  MUTT_SAMPLES_FOLDER="${PROJECT_SOURCE_DIR}/samples")
if(TARGET mutt_bernard)
  target_sources(mutt_terrier_tests PRIVATE tests/export_tests.cpp)
  target_link_libraries(mutt_terrier_tests PRIVATE mutt_bernard)
  target_compile_definitions(mutt_terrier_tests PRIVATE
    MUTT_WHIPPET="$<TARGET_FILE:whippet>" MUTT_BERNARD="$<TARGET_FILE:bernard>")
  add_dependencies(mutt_terrier_tests whippet bernard)
endif()
add_custom_target(mutt_update_reference
  COMMAND "${CMAKE_COMMAND}" -E env MUTT_UPDATE_REFERENCE=1
    $<TARGET_FILE:mutt_terrier_tests> "the scripting reference in the repository matches the engine"
  USES_TERMINAL)

# Compares drawn scenes with the pictures in images/references. To replace the pictures, build mutt_update_images, and
# review the change like code.
mutt_add_tests(terrier
  TARGET mutt_image_tests
  SOURCES
    images/image_compare.cpp
    images/image_tests.cpp
  LABELS gpu)
target_compile_definitions(mutt_image_tests PRIVATE
  MUTT_SAMPLES_FOLDER="${PROJECT_SOURCE_DIR}/samples"
  MUTT_REFERENCE_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}/images/references"
  MUTT_OUTPUT_FOLDER="${CMAKE_BINARY_DIR}/test-output"
  ${MUTT_TEST_FONT_DEFINITIONS})
if(TARGET mutt_kelpie)
  target_sources(mutt_image_tests PRIVATE images/assistant_tests.cpp)
  target_link_libraries(mutt_image_tests PRIVATE mutt_kelpie)
endif()
add_custom_target(mutt_update_images
  COMMAND "${CMAKE_COMMAND}" -E env MUTT_UPDATE_IMAGES=1 $<TARGET_FILE:mutt_image_tests>
  USES_TERMINAL)

# Checks that this machine can open a GPU device, load the compiled shaders, and draw. Run by hand or in CI, where it
# also reports which adapter SDL_GPU selected (docs/specs/mutt.md §7.3).
add_executable(mutt_gpu_smoke smoke/gpu_smoke.cpp)
mutt_embed_shaders(mutt_gpu_smoke smoke/triangle.vert.hlsl smoke/triangle.frag.hlsl)
target_link_libraries(mutt_gpu_smoke PRIVATE mutt_compiler SDL3::SDL3)
set_target_properties(mutt_gpu_smoke PROPERTIES FOLDER tests)

add_test(NAME "terrier: gpu smoke" COMMAND mutt_gpu_smoke)
set_tests_properties("terrier: gpu smoke" PROPERTIES LABELS "terrier;gpu")

# Benchmarks run by hand, because the timing of shared machines is unreliable. The commit is the one that was configured.
find_package(Git QUIET)
if(GIT_FOUND)
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" OUTPUT_VARIABLE mutt_commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
# The sanitizers have their own operator new, so nothing else can count allocations. Times would mean nothing either.
if(NOT MUTT_SANITIZE)
  add_executable(mutt_bench bench/allocations.cpp bench/bench.cpp)
  target_link_libraries(mutt_bench PRIVATE mutt_engine mutt_compiler SDL3::SDL3 box2d)
  target_compile_definitions(mutt_bench PRIVATE
    MUTT_BENCH_PROJECT="${CMAKE_CURRENT_SOURCE_DIR}/bench/project"
    MUTT_COMMIT="${mutt_commit}")
  set_target_properties(mutt_bench PROPERTIES FOLDER tests)
endif()
add_custom_target(mutt_bench_index ALL
  COMMAND whippet --project "${CMAKE_CURRENT_SOURCE_DIR}/bench/project" --build-index --log-level warning
  VERBATIM)
set_target_properties(mutt_bench_index PROPERTIES FOLDER tests)
