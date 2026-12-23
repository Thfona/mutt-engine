# All editing logic, without a user interface, so that tests can make real edits. See docs/specs/shepherd.md §1.
mutt_add_module(shepherd
  SOURCES
    src/command.cpp
    src/document.cpp
    src/history.cpp
  DEPENDS engine)

if(MUTT_BUILD_TESTS)
  mutt_add_tests(shepherd
    SOURCES
      tests/document_tests.cpp
      tests/history_tests.cpp
      tests/undo_tests.cpp
    LIBRARIES mutt_terrier)
endif()
