mutt_add_module(dachshund
  SOURCES
    src/dachshund_module.cpp
    src/outlines.cpp
    src/tilemap.cpp
    src/tileset.cpp
  DEPENDS basenji beagle collie labrador corgi dalmatian boxer)

mutt_add_tests(dachshund
  SOURCES
    tests/tile_collision_tests.cpp
    tests/tilemap_tests.cpp
    tests/tileset_tests.cpp)
