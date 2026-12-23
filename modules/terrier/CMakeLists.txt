add_library(mutt_terrier STATIC
  src/callback_recorder.cpp
  src/headless_engine.cpp)
target_include_directories(mutt_terrier PUBLIC include)
target_link_libraries(mutt_terrier PUBLIC mutt_engine PRIVATE mutt_compiler)
set_target_properties(mutt_terrier PROPERTIES FOLDER tests)

mutt_add_tests(terrier
  SOURCES
    tests/lifecycle_tests.cpp)

# Checks that this machine can open a GPU device, load the compiled shaders, and draw. Run by hand or in CI, where it
# also reports which adapter SDL_GPU selected (docs/specs/mutt.md §7.3).
add_executable(mutt_gpu_smoke smoke/gpu_smoke.cpp)
mutt_embed_shaders(mutt_gpu_smoke smoke/triangle.vert.hlsl smoke/triangle.frag.hlsl)
target_link_libraries(mutt_gpu_smoke PRIVATE mutt_compiler SDL3::SDL3)
set_target_properties(mutt_gpu_smoke PROPERTIES FOLDER tests)

add_test(NAME "terrier: gpu smoke" COMMAND mutt_gpu_smoke)
set_tests_properties("terrier: gpu smoke" PROPERTIES LABELS "terrier;gpu")
