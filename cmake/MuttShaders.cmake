# Compiles HLSL to every format the engine needs (REN-028), with SDL_shadercross.

include(MuttPins)

set(MUTT_SHADERCROSS "" CACHE FILEPATH "Existing shadercross program. If empty, it is built once at configure time")

if(NOT MUTT_SHADERCROSS)
  # The tool is a separate project shared by every preset, so engine changes never rebuild it.
  string(SUBSTRING "${MUTT_SHADERCROSS_COMMIT}" 0 12 mutt_shadercross_short)
  # The number at the end changes when cmake/shadercross builds it in another way.
  set(mutt_shadercross_dir "${PROJECT_SOURCE_DIR}/build/tools/shadercross-${mutt_shadercross_short}-2")
  set(mutt_shadercross_program "${mutt_shadercross_dir}/bin/shadercross${CMAKE_EXECUTABLE_SUFFIX}")
  if(NOT EXISTS "${mutt_shadercross_program}")
    message(STATUS "Building the shader compiler. This happens once and takes a few minutes")
    execute_process(
      COMMAND "${CMAKE_COMMAND}" -S "${PROJECT_SOURCE_DIR}/cmake/shadercross" -B "${mutt_shadercross_dir}"
        -G "${CMAKE_GENERATOR}" -DCMAKE_BUILD_TYPE=Release
        "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
        "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}" "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
      RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0)
      message(FATAL_ERROR "Could not configure the shader compiler:\n${output}")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${mutt_shadercross_dir}" --target shadercross
      RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0 OR NOT EXISTS "${mutt_shadercross_program}")
      message(FATAL_ERROR "Could not build the shader compiler:\n${output}")
    endif()
  endif()
  set(MUTT_SHADERCROSS_PROGRAM "${mutt_shadercross_program}")
else()
  set(MUTT_SHADERCROSS_PROGRAM "${MUTT_SHADERCROSS}")
endif()

# The programs of the engine compile the shaders of games with it. They look for it beside themselves, and in this folder.
# The library of DXC that it needs is beside it. dxil.dll is left out: this version of DXC never uses it, and its license
# only allows it to be passed on under conditions.
get_filename_component(mutt_shadercross_folder "${MUTT_SHADERCROSS_PROGRAM}" DIRECTORY)
file(GLOB MUTT_SHADERCROSS_FILES "${MUTT_SHADERCROSS_PROGRAM}"
  "${mutt_shadercross_folder}/dxcompiler.dll" "${mutt_shadercross_folder}/libdxcompiler.so")
file(COPY ${MUTT_SHADERCROSS_FILES} DESTINATION "${PROJECT_BINARY_DIR}/shadercross")

# mutt_embed_shaders(<target> <shader.hlsl>...)
#
# Files are named <name>.vert.hlsl or <name>.frag.hlsl. For each, a private header <name>.<stage>.h defines the
# compiled code and the reflected resource counts as mutt::shaders::<name>_<stage>.
function(mutt_embed_shaders target)
  set(directory "${CMAKE_CURRENT_BINARY_DIR}/${target}_shaders")
  file(MAKE_DIRECTORY "${directory}")
  foreach(source IN LISTS ARGN)
    get_filename_component(source "${source}" ABSOLUTE)
    get_filename_component(file "${source}" NAME)
    if(NOT file MATCHES "^([A-Za-z0-9_]+)\\.(vert|frag)\\.hlsl$")
      message(FATAL_ERROR "${file}: expected <name>.vert.hlsl or <name>.frag.hlsl")
    endif()
    set(name "${CMAKE_MATCH_1}")
    set(stage "${CMAKE_MATCH_2}")
    set(base "${directory}/${name}.${stage}")
    if(stage STREQUAL "vert")
      set(stage_name vertex)
    else()
      set(stage_name fragment)
    endif()
    add_custom_command(
      OUTPUT "${base}.dxil" "${base}.spv" "${base}.json" "${base}.h"
      COMMAND "${MUTT_SHADERCROSS_PROGRAM}" "${source}" -s HLSL -d DXIL -t ${stage_name} -o "${base}.dxil"
      COMMAND "${MUTT_SHADERCROSS_PROGRAM}" "${source}" -s HLSL -d SPIRV -t ${stage_name} -o "${base}.spv"
      COMMAND "${MUTT_SHADERCROSS_PROGRAM}" "${source}" -s HLSL -d JSON -t ${stage_name} -o "${base}.json"
      COMMAND "${CMAKE_COMMAND}" -DBASE=${base} -DNAME=${name}_${stage}
        -P "${PROJECT_SOURCE_DIR}/cmake/EmbedShader.cmake"
      DEPENDS "${source}" "${PROJECT_SOURCE_DIR}/cmake/EmbedShader.cmake" "${MUTT_SHADERCROSS_PROGRAM}"
      COMMENT "Compiling shader ${file}"
      VERBATIM)
    target_sources(${target} PRIVATE "${base}.h")
  endforeach()
  target_include_directories(${target} PRIVATE "${directory}")
endfunction()
