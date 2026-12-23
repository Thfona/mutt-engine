mutt_add_module(dalmatian
  SOURCES
    src/camera.cpp
    src/dalmatian_module.cpp
    src/image.cpp
    src/null_gpu_device.cpp
    src/render_list.cpp
    src/renderer2d.cpp
    src/rendering_service.cpp
    src/screen_service.cpp
    src/sdl_gpu_device.cpp
    src/sprite_renderer.cpp
    src/texture.cpp
  DEPENDS basenji beagle newfoundland collie labrador corgi
  PRIVATE_LIBRARIES SDL3::SDL3 mutt_newfoundland_interop)

mutt_embed_shaders(mutt_dalmatian
  shaders/line.frag.hlsl
  shaders/line.vert.hlsl
  shaders/sprite.frag.hlsl
  shaders/sprite.vert.hlsl)

mutt_add_tests(dalmatian
  SOURCES
    tests/camera_tests.cpp
    tests/rendering_tests.cpp
    tests/texture_tests.cpp)

# Needs a GPU, or a software one.
mutt_add_tests(dalmatian
  TARGET mutt_dalmatian_gpu_tests
  SOURCES
    tests/gpu_tests.cpp
  LABELS gpu)
