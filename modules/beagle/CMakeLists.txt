mutt_add_module(beagle
  SOURCES
    src/debug_draw.cpp
    src/log.cpp
    src/profiler.cpp
    src/statistics.cpp
  DEPENDS basenji)

mutt_add_tests(beagle
  SOURCES
    tests/debug_draw_tests.cpp
    tests/log_tests.cpp
    tests/profiler_tests.cpp
    tests/statistics_tests.cpp)
