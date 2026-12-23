mutt_add_module(papillon
  SOURCES
    src/canvas_layout.cpp
    src/elements.cpp
    src/papillon_module.cpp
    src/ui_service.cpp
  DEPENDS basenji beagle collie labrador corgi vizsla dalmatian)

mutt_add_tests(papillon
  SOURCES
    tests/input_tests.cpp
    tests/layout_tests.cpp)
