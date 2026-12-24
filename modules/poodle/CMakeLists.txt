mutt_add_module(poodle
  SOURCES
    src/animator.cpp
    src/clip.cpp
    src/poodle_module.cpp
    src/states.cpp
  DEPENDS basenji beagle collie labrador corgi dalmatian)

mutt_add_tests(poodle
  SOURCES
    tests/animator_tests.cpp
    tests/clip_tests.cpp
    tests/event_tests.cpp
    tests/state_tests.cpp)
