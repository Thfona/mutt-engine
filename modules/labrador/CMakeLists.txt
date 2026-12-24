mutt_add_module(labrador
  SOURCES
    src/archive.cpp
    src/asset_index.cpp
    src/asset_loading.cpp
    src/asset_manager.cpp
    src/import_cache.cpp
    src/import_file.cpp
    src/save_service.cpp
    src/virtual_path.cpp
  DEPENDS basenji beagle newfoundland collie)

mutt_add_tests(labrador
  SOURCES
    tests/archive_tests.cpp
    tests/asset_index_tests.cpp
    tests/asset_loading_tests.cpp
    tests/asset_manager_tests.cpp
    tests/import_tests.cpp
    tests/save_tests.cpp)
