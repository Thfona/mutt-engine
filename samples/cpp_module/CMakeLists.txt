# A game with its own C++ code. It is built with the engine, but this file is also all that a separate project needs:
#   cmake -S samples/cpp_module -B build/game -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
#     -DCMAKE_PREFIX_PATH=<installed copy of the engine>
cmake_minimum_required(VERSION 3.25)
project(cpp_module LANGUAGES C CXX)

if(NOT COMMAND mutt_add_game)
  find_package(Mutt REQUIRED)
endif()

add_library(spinner STATIC src/spinner.cpp)
target_link_libraries(spinner PUBLIC mutt::engine)

mutt_add_game(cpp_module MODULES spinner)
