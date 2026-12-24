#include "mutt/basenji/string_id.h"

#include <functional>
#include <mutex>
#include <unordered_set>

namespace mutt::basenji {

namespace {

struct Hash {
    using is_transparent = void;
    std::size_t operator()(std::string_view text) const { return std::hash<std::string_view>()(text); }
};

}  // namespace

const std::string StringId::emptyText;

StringId::StringId(std::string_view text) {
    if (text.empty()) {
        return;
    }
    // Never destroyed, so names stay usable while static objects are being destroyed at exit.
    static std::mutex& mutex = *new std::mutex;
    static auto& names = *new std::unordered_set<std::string, Hash, std::equal_to<>>;
    std::scoped_lock lock(mutex);
    // Without a copy of the text for names that are known, because this happens in every frame.
    const auto known = names.find(text);
    text_ = known != names.end() ? &*known : &*names.emplace(text).first;
}

}  // namespace mutt::basenji
