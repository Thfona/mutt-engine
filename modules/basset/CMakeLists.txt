mutt_add_module(basset
  SOURCES
    src/audio_clip.cpp
    src/audio_listener.cpp
    src/audio_service.cpp
    src/audio_settings.cpp
    src/audio_source.cpp
    src/basset_module.cpp
    src/clip_player.cpp
    src/distance.cpp
    src/mixer.cpp
  DEPENDS basenji beagle newfoundland collie labrador corgi
  PRIVATE_LIBRARIES mutt_sdl3_mixer SDL3::SDL3)

mutt_add_tests(basset
  SOURCES
    tests/clip_player_tests.cpp
    tests/clip_tests.cpp
    tests/playing_tests.cpp
    tests/positional_tests.cpp)
if(MUTT_BUILD_TESTS)
  target_compile_definitions(mutt_basset_tests PRIVATE MUTT_AUDIO_FILES="${CMAKE_CURRENT_SOURCE_DIR}/tests/files")
endif()
