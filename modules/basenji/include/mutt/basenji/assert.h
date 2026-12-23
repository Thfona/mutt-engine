#pragma once

#include <string_view>

// Development checks, see docs/specs/basenji.md §3. MUTT_DEV is 1 in development builds and 0 in release builds.

namespace mutt::basenji {

struct AssertInfo {
    std::string_view condition;
    std::string_view message;
    std::string_view file;
    int line = 0;
};

// Called when an assertion fails. A handler may throw to unwind, which the test handler does. If it returns, the
// program continues.
using AssertHandler = void (*)(const AssertInfo&);

// Installs a handler and returns the previous one. Passing nullptr restores the default, which prints and aborts.
AssertHandler setAssertHandler(AssertHandler handler);

void failAssert(const AssertInfo& info);

// Records the calling thread as the main thread. Called once at startup.
void setMainThread();
bool isMainThread();

}  // namespace mutt::basenji

#if MUTT_DEV
#define MUTT_ASSERT_MSG(condition, text)                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            ::mutt::basenji::failAssert({#condition, text, __FILE__, __LINE__});               \
        }                                                                                      \
    } while (false)
#else
#define MUTT_ASSERT_MSG(condition, text) static_cast<void>(sizeof(!(condition)))
#endif

#define MUTT_ASSERT(condition) MUTT_ASSERT_MSG(condition, "")
#define MUTT_ASSERT_MAIN_THREAD() \
    MUTT_ASSERT_MSG(::mutt::basenji::isMainThread(), "this function may only be called from the main thread")
