mutt_add_module(basenji
  SOURCES
    src/assert.cpp
    src/id.cpp
    src/jobs.cpp
    src/math.cpp
    src/string_id.cpp)

target_compile_definitions(mutt_basenji PUBLIC MUTT_DEV=$<NOT:$<CONFIG:Release,MinSizeRel>>)
find_package(Threads REQUIRED)
target_link_libraries(mutt_basenji PUBLIC Threads::Threads)

mutt_add_tests(basenji
  SOURCES
    tests/assert_tests.cpp
    tests/handle_tests.cpp
    tests/id_tests.cpp
    tests/jobs_tests.cpp
    tests/math_tests.cpp
    tests/result_tests.cpp)
