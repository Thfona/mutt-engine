# The library that both programs use. It links the runtime modules together (docs/specs/mutt.md §1).
add_library(mutt_engine STATIC src/check.cpp src/engine.cpp src/project.cpp src/window_settings.cpp)
add_library(mutt::engine ALIAS mutt_engine)
target_include_directories(mutt_engine PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_link_libraries(mutt_engine
  PUBLIC mutt_newfoundland mutt_collie mutt_labrador mutt_corgi mutt_greyhound mutt_dalmatian mutt_boxer mutt_vizsla mutt_husky mutt_dachshund
    mutt_bloodhound mutt_poodle mutt_papillon mutt_basset
  PRIVATE $<BUILD_INTERFACE:mutt_compiler>)
set_target_properties(mutt_engine PROPERTIES FOLDER modules)
