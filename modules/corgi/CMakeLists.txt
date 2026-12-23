mutt_add_module(corgi
  SOURCES
    src/component.cpp
    src/events.cpp
    src/game_object.cpp
    src/prefab_file.cpp
    src/register_types.cpp
    src/scene.cpp
    src/scene_edit.cpp
    src/scene_file.cpp
    src/scene_service.cpp
    src/scene_writer.cpp
    src/transform.cpp
    src/world.cpp
  DEPENDS basenji beagle collie labrador)

mutt_add_tests(corgi
  SOURCES
    tests/event_tests.cpp
    tests/hierarchy_tests.cpp
    tests/lifecycle_tests.cpp
    tests/persistent_tests.cpp
    tests/prefab_tests.cpp
    tests/scene_edit_tests.cpp
    tests/scene_file_tests.cpp
    tests/scene_load_tests.cpp
    tests/scene_tests.cpp
    tests/transform_tests.cpp)
