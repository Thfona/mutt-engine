#pragma once

#include <string_view>

namespace mutt {

// Such as "0.1.0". See docs/specs/mutt.md §7.5.
std::string_view engineVersion();

}  // namespace mutt
