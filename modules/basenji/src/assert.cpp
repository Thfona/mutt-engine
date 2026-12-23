#include "mutt/basenji/assert.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace mutt::basenji {
namespace {

void defaultHandler(const AssertInfo& info) {
    std::fprintf(stderr, "Assertion failed: %.*s\n  %.*s\n  at %.*s:%d\n", static_cast<int>(info.condition.size()),
                 info.condition.data(), static_cast<int>(info.message.size()), info.message.data(),
                 static_cast<int>(info.file.size()), info.file.data(), info.line);
    std::fflush(stderr);
    std::abort();
}

std::atomic<AssertHandler> currentHandler{&defaultHandler};
std::atomic<std::thread::id> mainThread{};

}  // namespace

AssertHandler setAssertHandler(AssertHandler handler) {
    return currentHandler.exchange(handler ? handler : &defaultHandler);
}

void failAssert(const AssertInfo& info) {
    currentHandler.load()(info);
}

void setMainThread() {
    mainThread.store(std::this_thread::get_id());
}

bool isMainThread() {
    return mainThread.load() == std::this_thread::get_id();
}

}  // namespace mutt::basenji
