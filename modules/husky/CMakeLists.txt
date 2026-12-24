mutt_add_module(husky
  SOURCES
    src/bindings.cpp
    src/convert.cpp
    src/husky_module.cpp
    src/properties.cpp
    src/reload.cpp
    src/runtime.cpp
    src/sandbox.cpp
    src/script.cpp
    src/tasks.cpp
    src/values.cpp
  DEPENDS basenji beagle collie labrador corgi
  PRIVATE_LIBRARIES mutt_lua)

mutt_add_tests(husky
  SOURCES
    tests/api_tests.cpp
    tests/event_tests.cpp
    tests/property_tests.cpp
    tests/reload_tests.cpp
    tests/sandbox_tests.cpp
    tests/script_tests.cpp
    tests/task_tests.cpp)
