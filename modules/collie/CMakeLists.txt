mutt_add_module(collie
  SOURCES
    src/aliases.cpp
    src/json.cpp
    src/migrations.cpp
    src/registry.cpp
    src/serialize.cpp
    src/value.cpp
  DEPENDS basenji beagle
  PRIVATE_LIBRARIES $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>)

mutt_add_tests(collie
  SOURCES
    tests/aliases_tests.cpp
    tests/migration_tests.cpp
    tests/registry_tests.cpp
    tests/serialize_tests.cpp
    tests/value_tests.cpp)
