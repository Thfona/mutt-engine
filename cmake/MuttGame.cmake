# mutt_add_game(<name> [MODULES <library>...] [EDITOR_MODULES <library>...])
#
# Defines the program <name>, which runs games like Whippet, and <name>_editor, which is the editor. Both have the C++
# modules. Each module is a library with one MUTT_GAME_MODULE(<library>, <class>) in its code.
#
# Only the editor has the editor modules. They are libraries with one MUTT_GAME_EDITOR_MODULE(<library>, <class>), and link
# mutt::imgui. A copy of the engine without the editor has no such library, so they are best added inside of
# if(TARGET mutt::shepherd_ui).
#
# See docs/specs/shepherd.md §2.3.
#
# MUTT_GAME_FILES is the folder with the files that both programs need. Copies of the engine set it, and so does the
# engine itself.
function(mutt_add_game name)
  cmake_parse_arguments(ARG "" "" "MODULES;EDITOR_MODULES" ${ARGN})
  if(ARG_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "mutt_add_game: unknown arguments: ${ARG_UNPARSED_ARGUMENTS}")
  endif()
  set(MUTT_DECLARATIONS "")
  set(MUTT_CREATIONS "")
  set(MUTT_EDITOR_DECLARATIONS "")
  set(MUTT_EDITOR_CREATIONS "")
  foreach(module IN LISTS ARG_MODULES ARG_EDITOR_MODULES)
    if(NOT module MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
      message(FATAL_ERROR "mutt_add_game: \"${module}\" must be a name that C++ allows")
    endif()
    if(NOT TARGET ${module})
      message(FATAL_ERROR "mutt_add_game: there is no library \"${module}\". Add it before the game")
    endif()
    if(module IN_LIST ARG_EDITOR_MODULES)
      string(APPEND MUTT_EDITOR_DECLARATIONS
        "std::unique_ptr<mutt::shepherd::EditorModule> mutt_create_editor_${module}();\n")
      string(APPEND MUTT_EDITOR_CREATIONS "    modules.push_back(mutt_create_editor_${module}());\n")
      continue()
    endif()
    string(APPEND MUTT_DECLARATIONS "std::unique_ptr<mutt::corgi::Module> mutt_create_${module}();\n")
    string(APPEND MUTT_CREATIONS "    modules.push_back(mutt_create_${module}());\n")
  endforeach()

  set(kinds game)
  if(TARGET mutt::shepherd_ui)
    list(APPEND kinds editor)
  endif()
  foreach(kind IN LISTS kinds)
    if(kind STREQUAL "game")
      set(target "${name}")
      set(library mutt::whippet)
    else()
      set(target "${name}_editor")
      set(library mutt::shepherd_ui)
    endif()
    set(main "${CMAKE_CURRENT_BINARY_DIR}/${target}_main.cpp")
    configure_file("${MUTT_GAME_FILES}/${kind}_main.cpp.in" "${main}" @ONLY)
    add_executable(${target} "${main}")
    target_link_libraries(${target} PRIVATE ${ARG_MODULES} ${library})
    if(kind STREQUAL "editor")
      target_link_libraries(${target} PRIVATE ${ARG_EDITOR_MODULES})
    endif()
    if(WIN32)
      # With it, arguments arrive as UTF-8, like every other text in the engine.
      target_sources(${target} PRIVATE "${MUTT_GAME_FILES}/whippet.manifest")
      if(kind STREQUAL "editor")
        target_sources(${target} PRIVATE "${MUTT_GAME_FILES}/shepherd.rc")
      endif()
    endif()
  endforeach()
endfunction()
