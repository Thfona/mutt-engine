mutt_add_module(greyhound
  SOURCES
    src/game_loop.cpp
    src/greyhound_module.cpp
    src/time_service.cpp
  DEPENDS basenji beagle newfoundland collie corgi)

mutt_add_tests(greyhound
  SOURCES
    tests/game_loop_tests.cpp)
