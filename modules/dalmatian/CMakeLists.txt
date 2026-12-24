# The last resort for characters that no font of a game has.
mutt_embed_file(resources/Anta-Regular.ttf engine_font MUTT_ENGINE_FONT_HEADER)

# What the shaders of games include.
mutt_embed_file(resources/mutt/sprite.hlsli mutt_sprite_hlsli MUTT_SPRITE_HLSLI_HEADER)
mutt_embed_file(resources/mutt/screen.hlsli mutt_screen_hlsli MUTT_SCREEN_HLSLI_HEADER)

mutt_add_module(dalmatian
  SOURCES
    src/camera.cpp
    src/dalmatian_module.cpp
    src/font.cpp
    src/font_library.cpp
    src/image.cpp
    src/lights.cpp
    src/material.cpp
    src/null_gpu_device.cpp
    src/particle_emitter.cpp
    src/render_list.cpp
    src/renderer2d.cpp
    src/rendering_service.cpp
    src/resolution.cpp
    src/screen_service.cpp
    src/shader.cpp
    src/shader_source.cpp
    src/sdl_gpu_device.cpp
    src/sort_group.cpp
    src/sprite_renderer.cpp
    src/text.cpp
    src/text_fonts.cpp
    src/text_renderer.cpp
    src/texture.cpp
    src/texture_packer.cpp
    "${MUTT_ENGINE_FONT_HEADER}"
    "${MUTT_SPRITE_HLSLI_HEADER}"
    "${MUTT_SCREEN_HLSLI_HEADER}"
  DEPENDS basenji beagle newfoundland collie labrador corgi
  PRIVATE_LIBRARIES SDL3::SDL3 mutt_sdl3_ttf $<BUILD_INTERFACE:mutt_newfoundland_interop>)
target_include_directories(mutt_dalmatian PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/resources")

# Raw SDL_GPU objects, for the panels of the editor only (docs/specs/mutt.md §1.3).
add_library(mutt_dalmatian_interop INTERFACE)
target_include_directories(mutt_dalmatian_interop INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src/interop")
target_link_libraries(mutt_dalmatian_interop INTERFACE mutt_dalmatian SDL3::SDL3)

mutt_embed_shaders(mutt_dalmatian
  shaders/light.frag.hlsl
  shaders/light.vert.hlsl
  shaders/line.frag.hlsl
  shaders/line.vert.hlsl
  shaders/lit.frag.hlsl
  shaders/missing.frag.hlsl
  shaders/silhouette.frag.hlsl
  shaders/sprite.frag.hlsl
  shaders/sprite.vert.hlsl)

mutt_add_tests(dalmatian
  SOURCES
    tests/camera_tests.cpp
    tests/light_tests.cpp
    tests/material_tests.cpp
    tests/particle_tests.cpp
    tests/rendering_tests.cpp
    tests/resolution_tests.cpp
    tests/shader_source_tests.cpp
    tests/text_tests.cpp
    tests/texture_packer_tests.cpp
    tests/texture_tests.cpp)

# Needs a GPU, or a software one.
mutt_add_tests(dalmatian
  TARGET mutt_dalmatian_gpu_tests
  SOURCES
    tests/gpu_tests.cpp
  LABELS gpu)

if(MUTT_BUILD_TESTS)
  target_compile_definitions(mutt_dalmatian_tests PRIVATE ${MUTT_TEST_FONT_DEFINITIONS}
    MUTT_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
  # For the tests of what is not public.
  target_include_directories(mutt_dalmatian_tests PRIVATE src)
  target_compile_definitions(mutt_dalmatian_gpu_tests PRIVATE ${MUTT_TEST_FONT_DEFINITIONS})
endif()
