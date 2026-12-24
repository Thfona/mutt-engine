include(MuttLicenses)
mutt_embed_file("${MUTT_NOTICES}" notices MUTT_NOTICES_HEADER)
mutt_embed_file("${PROJECT_SOURCE_DIR}/modules/shepherd/resources/logo.png" default_icon MUTT_DEFAULT_ICON_HEADER)

mutt_add_module(bernard
  SOURCES
    src/export.cpp
    src/plan.cpp
    src/program_file.cpp
    src/settings.cpp
    "${MUTT_NOTICES_HEADER}"
    "${MUTT_DEFAULT_ICON_HEADER}"
  DEPENDS basenji beagle newfoundland collie labrador)
target_include_directories(mutt_bernard PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/resources")

# The program also needs the engine, which knows what kinds of assets there are.
add_executable(bernard app/main.cpp)
if(WIN32)
  target_sources(bernard PRIVATE ../whippet/src/whippet.manifest)
endif()
target_link_libraries(bernard PRIVATE mutt_bernard mutt_engine mutt_compiler)

if(MUTT_BUILD_TESTS)
  mutt_add_tests(bernard
    SOURCES
      tests/plan_tests.cpp)
endif()
