mutt_add_module(vizsla
  SOURCES
    src/actions.cpp
    src/input_service.cpp
    src/vizsla_module.cpp
  DEPENDS basenji beagle newfoundland collie corgi)

mutt_add_tests(vizsla
  SOURCES
    tests/input_tests.cpp)
