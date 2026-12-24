mutt_add_module(bloodhound
  SOURCES
    src/bloodhound_module.cpp
    src/nav_grid.cpp
    src/nav_map.cpp
    src/nav_service.cpp
  DEPENDS basenji beagle collie corgi dachshund)

mutt_add_tests(bloodhound
  SOURCES
    tests/nav_grid_tests.cpp
    tests/nav_map_tests.cpp)
