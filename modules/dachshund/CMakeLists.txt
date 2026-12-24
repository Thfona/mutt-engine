mutt_add_module(dachshund
  SOURCES
    src/cells.cpp
    src/dachshund_module.cpp
    src/map_object.cpp
    src/outlines.cpp
    src/tilemap.cpp
    src/tileset.cpp
  DEPENDS basenji beagle collie labrador corgi dalmatian boxer)

mutt_add_tests(dachshund
  SOURCES
    tests/cell_tests.cpp
    tests/map_object_tests.cpp
    tests/tile_collision_tests.cpp
    tests/tilemap_tests.cpp
    tests/tileset_tests.cpp)
