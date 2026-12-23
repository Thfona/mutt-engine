# Compiler settings for engine code. Third-party code does not use them.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# Sanitizers apply to every target, because partly instrumented programs give false reports.
if(MUTT_SANITIZE)
  add_compile_options(-fsanitize=${MUTT_SANITIZE} -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${MUTT_SANITIZE})
endif()

add_library(mutt_compiler INTERFACE)
target_compile_features(mutt_compiler INTERFACE cxx_std_20)
if(WIN32)
  target_compile_definitions(mutt_compiler INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

if(MSVC)
  target_compile_options(mutt_compiler INTERFACE /W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus /Zc:preprocessor)
  if(MUTT_WARNINGS_AS_ERRORS)
    target_compile_options(mutt_compiler INTERFACE /WX)
  endif()
else()
  target_compile_options(mutt_compiler INTERFACE -Wall -Wextra -Wpedantic -Wnon-virtual-dtor -Woverloaded-virtual)
  if(MUTT_WARNINGS_AS_ERRORS)
    target_compile_options(mutt_compiler INTERFACE -Werror)
  endif()
endif()
