mutt_add_module(boxer
  SOURCES
    src/boxer_module.cpp
    src/character_controller.cpp
    src/collider.cpp
    src/ground.cpp
    src/physics_debug_draw.cpp
    src/physics_service.cpp
    src/rigidbody.cpp
    src/simulation.cpp
  DEPENDS basenji beagle collie corgi
  PRIVATE_LIBRARIES box2d::box2d)

mutt_add_tests(boxer
  SOURCES
    tests/body_tests.cpp
    tests/character_tests.cpp
    tests/event_tests.cpp
    tests/ground_tests.cpp
    tests/platform_tests.cpp
    tests/query_tests.cpp)
