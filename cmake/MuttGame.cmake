# mutt_finish_game_program(<target>)
#
# Release builds are what players get. They need no files beside them, and open no console window on Windows. The
# libraries of the engine carry the same C++ runtime. See docs/specs/bernard.md §4.
function(mutt_finish_game_program target)
  if(MSVC)
    target_link_options(${target} PRIVATE
      "$<$<CONFIG:Release,MinSizeRel>:/SUBSYSTEM:WINDOWS;/ENTRY:mainCRTStartup>")
  elseif(NOT APPLE)
    target_link_options(${target} PRIVATE "$<$<CONFIG:Release,MinSizeRel>:-static-libstdc++;-static-libgcc>")
  endif()
endfunction()

# Lets the editor start without a window for text on Windows. It writes to the console it was started from.
function(mutt_hide_console target)
  if(MSVC)
    target_link_options(${target} PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
  endif()
endfunction()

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
# The editor exports games with the release build of <name>. It looks for it in the folder "release" beside this build
# folder, or in MUTT_RELEASE_FOLDER. See docs/specs/bernard.md §6.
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

  # What the editor needs to know about the release build.
  if(MUTT_RELEASE_FOLDER)
    set(release "${MUTT_RELEASE_FOLDER}")
  elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(release "${CMAKE_BINARY_DIR}")
  else()
    get_filename_component(release "${CMAKE_BINARY_DIR}/../release" ABSOLUTE)
  endif()
  file(RELATIVE_PATH inside "${CMAKE_BINARY_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
  get_filename_component(MUTT_PROGRAM "${release}/${inside}/${name}${CMAKE_EXECUTABLE_SUFFIX}" ABSOLUTE)
  set(MUTT_BUILD_COMMAND "cmake --build \"${release}\" --target ${name}")
  if(NOT EXISTS "${release}/CMakeCache.txt")
    set(configure "cmake -S \"${CMAKE_SOURCE_DIR}\" -B \"${release}\" -G \"${CMAKE_GENERATOR}\" -DCMAKE_BUILD_TYPE=Release")
    if(Mutt_DIR)
      string(APPEND configure " \"-DMutt_DIR=${Mutt_DIR}\"")
    endif()
    set(MUTT_BUILD_COMMAND "${configure}\n${MUTT_BUILD_COMMAND}")
  endif()
  set(folders "")
  foreach(module IN LISTS ARG_MODULES)
    get_target_property(sources ${module} SOURCES)
    get_target_property(folder ${module} SOURCE_DIR)
    foreach(source IN LISTS sources)
      if(NOT source MATCHES "^\\$<")
        get_filename_component(source "${source}" ABSOLUTE BASE_DIR "${folder}")
        get_filename_component(source "${source}" DIRECTORY)
        list(APPEND folders "${source}")
      endif()
    endforeach()
  endforeach()
  list(REMOVE_DUPLICATES folders)
  set(MUTT_SOURCE_FOLDERS "")
  foreach(folder IN LISTS folders)
    string(APPEND MUTT_SOURCE_FOLDERS "R\"mutt(${folder})mutt\", ")
  endforeach()

  set(kinds game)
  if(TARGET mutt::shepherd_ui)
    list(APPEND kinds editor)
  endif()
  if(TARGET mutt::kelpie)
    list(APPEND kinds mcp)
  endif()
  foreach(kind IN LISTS kinds)
    if(kind STREQUAL "game")
      set(target "${name}")
      set(library mutt::whippet)
    elseif(kind STREQUAL "mcp")
      set(target "${name}_mcp")
      set(library mutt::kelpie)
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
      mutt_hide_console(${target})
    endif()
    if(kind STREQUAL "game")
      mutt_finish_game_program(${target})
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
