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

# The Inspector's control for the speed. Only the editor of the game contains it.
if(TARGET mutt::shepherd_ui)
  add_library(spinner_editor STATIC editor/spinner_editor.cpp)
  target_link_libraries(spinner_editor PRIVATE mutt::shepherd mutt::imgui)
  set(editor_modules EDITOR_MODULES spinner_editor)
endif()

mutt_add_game(cpp_module MODULES spinner ${editor_modules})
