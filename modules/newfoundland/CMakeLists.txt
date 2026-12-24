mutt_add_module(newfoundland
  SOURCES
    src/file_lock.cpp
    src/file_system.cpp
    src/icon.cpp
    src/keys.cpp
    src/null_platform.cpp
    src/process.cpp
    src/sdl_platform.cpp
    src/thread.cpp
  DEPENDS basenji beagle
  PRIVATE_LIBRARIES SDL3::SDL3)

# Raw SDL objects for the few modules that need them (docs/specs/mutt.md §1.3). Only Dalmatian, Basset, and Shepherd
# may link this.
add_library(mutt_newfoundland_interop INTERFACE)
target_include_directories(mutt_newfoundland_interop INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src/interop")
target_link_libraries(mutt_newfoundland_interop INTERFACE mutt_newfoundland SDL3::SDL3)

if(MUTT_BUILD_TESTS)
  add_executable(mutt_atomic_writer tests/atomic_writer.cpp)
  target_link_libraries(mutt_atomic_writer PRIVATE mutt_compiler mutt_newfoundland)
endif()

mutt_add_tests(newfoundland
  SOURCES
    tests/file_system_tests.cpp
    tests/gamepad_tests.cpp
    tests/platform_tests.cpp
  LIBRARIES SDL3::SDL3)
if(MUTT_BUILD_TESTS)
  target_compile_definitions(mutt_newfoundland_tests PRIVATE
    MUTT_ATOMIC_WRITER="$<TARGET_FILE:mutt_atomic_writer>"
    MUTT_CMAKE="${CMAKE_COMMAND}")
  add_dependencies(mutt_newfoundland_tests mutt_atomic_writer)
endif()
