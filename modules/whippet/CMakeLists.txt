# The program is a thin layer over this library, so that games with C++ code can make their own.
mutt_add_module(whippet
  SOURCES
    src/runner.cpp
  DEPENDS engine)

add_executable(whippet src/main.cpp)
if(WIN32)
  target_sources(whippet PRIVATE src/whippet.manifest)
endif()
target_link_libraries(whippet PRIVATE mutt_whippet mutt_compiler)
mutt_finish_game_program(whippet)

mutt_add_tests(whippet
  SOURCES
    tests/runner_tests.cpp)
