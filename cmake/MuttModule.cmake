# mutt_add_module(<breed> SOURCES ... [DEPENDS <breed>...] [PRIVATE_LIBRARIES ...])
#
# Defines the static library mutt_<breed>. DEPENDS lists engine modules and must match the table in
# docs/specs/mutt.md §1.1. Third-party libraries are always private.
function(mutt_add_module breed)
  cmake_parse_arguments(ARG "" "" "SOURCES;DEPENDS;PRIVATE_LIBRARIES" ${ARGN})
  set(target mutt_${breed})
  add_library(${target} STATIC ${ARG_SOURCES})
  add_library(mutt::${breed} ALIAS ${target})
  target_include_directories(${target}
    PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:mutt_compiler>)
  foreach(dependency IN LISTS ARG_DEPENDS)
    target_link_libraries(${target} PUBLIC mutt_${dependency})
  endforeach()
  foreach(library IN LISTS ARG_PRIVATE_LIBRARIES)
    target_link_libraries(${target} PRIVATE ${library})
  endforeach()
  target_compile_features(${target} PUBLIC cxx_std_20)
  set_target_properties(${target} PROPERTIES FOLDER modules)
endfunction()

# mutt_add_tests(<breed> SOURCES ... [LIBRARIES ...] [TARGET <name>] [LABELS ...])
#
# Defines a test program. Every test gets the breed as a label, so `ctest -L boxer` runs one module's tests. More labels
# are joined to it, as in "dalmatian-gpu", because catch_discover_tests keeps only the first of a list. CTest looks for
# text inside labels, so `-L dalmatian` and `-LE gpu` both work.
#
# Tests with the label "gpu" count as three processors for `ctest -j`, because a graphics driver can refuse to create
# a device while many programs do the same.
function(mutt_add_tests breed)
  if(NOT MUTT_BUILD_TESTS)
    return()
  endif()
  cmake_parse_arguments(ARG "" "TARGET" "SOURCES;LIBRARIES;LABELS" ${ARGN})
  if(NOT ARG_TARGET)
    set(ARG_TARGET mutt_${breed}_tests)
  endif()
  add_executable(${ARG_TARGET} ${ARG_SOURCES})
  target_link_libraries(${ARG_TARGET} PRIVATE mutt_compiler ${ARG_LIBRARIES} Catch2::Catch2WithMain)
  if(TARGET mutt_${breed})
    target_link_libraries(${ARG_TARGET} PRIVATE mutt_${breed})
  endif()
  set_target_properties(${ARG_TARGET} PROPERTIES FOLDER tests)
  list(JOIN ARG_LABELS "-" labels)
  if(labels)
    set(labels "${breed}-${labels}")
  else()
    set(labels "${breed}")
  endif()
  set(processors)
  if("gpu" IN_LIST ARG_LABELS)
    set(processors PROCESSORS 3)
  endif()
  catch_discover_tests(${ARG_TARGET} TEST_PREFIX "${breed}: " DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "${labels}" ${processors})
endfunction()

# mutt_embed_file(<file> <name> <header variable>)
#
# Makes a private header <name>.h that defines the bytes of the file as mutt::resources::<name>, and sets the variable
# to its path. List the header among the sources of each target that includes it.
function(mutt_embed_file file name header)
  get_filename_component(file "${file}" ABSOLUTE)
  set(output "${CMAKE_CURRENT_BINARY_DIR}/resources/${name}.h")
  add_custom_command(
    OUTPUT "${output}"
    COMMAND "${CMAKE_COMMAND}" -DFILE=${file} -DHEADER=${output} -DNAME=${name}
      -P "${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${file}" "${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    COMMENT "Embedding ${name}"
    VERBATIM)
  set(${header} "${output}" PARENT_SCOPE)
endfunction()
