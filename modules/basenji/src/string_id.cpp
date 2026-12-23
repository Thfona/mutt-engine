#include "mutt/basenji/string_id.h"

#include <mutex>
#include <unordered_set>

namespace mutt::basenji {

const std::string StringId::emptyText;

StringId::StringId(std::string_view text) {
    if (text.empty()) {
        return;
    }
    // Never destroyed, so names stay usable while static objects are being destroyed at exit.
    static std::mutex& mutex = *new std::mutex;
    static std::unordered_set<std::string>& names = *new std::unordered_set<std::string>;
    std::scoped_lock lock(mutex);
    text_ = &*names.emplace(text).first;
}

}  // namespace mutt::basenji
