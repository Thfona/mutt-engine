#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace mutt::basenji {

// An interned name that is quick to compare. Interned text is kept until the program ends. Safe from any thread.
class StringId {
public:
    StringId() = default;
    explicit StringId(std::string_view text);

    const std::string& text() const { return *text_; }
    bool empty() const { return text_->empty(); }

    friend bool operator==(StringId a, StringId b) { return a.text_ == b.text_; }

private:
    friend struct std::hash<StringId>;
    static const std::string emptyText;
    const std::string* text_ = &emptyText;
};

}  // namespace mutt::basenji

template <>
struct std::hash<mutt::basenji::StringId> {
    std::size_t operator()(mutt::basenji::StringId id) const noexcept {
        return std::hash<const std::string*>{}(id.text_);
    }
};

namespace mutt {
using namespace basenji;
}
