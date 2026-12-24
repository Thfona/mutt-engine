#pragma once

namespace mutt::newfoundland {

// Threads that SDL did not start need one if they use files or other parts of this module. When it is destroyed, it
// releases what SDL keeps for the thread, such as the text of its last error.
class ThreadCleanup {
public:
    ThreadCleanup() = default;
    ~ThreadCleanup();
    ThreadCleanup(const ThreadCleanup&) = delete;
    ThreadCleanup& operator=(const ThreadCleanup&) = delete;
};

}  // namespace mutt::newfoundland
