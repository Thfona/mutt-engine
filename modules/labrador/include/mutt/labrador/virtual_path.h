#pragma once

#include <string>
#include <string_view>

#include "mutt/basenji/result.h"

// Paths such as res://hero.png. See docs/specs/labrador.md §1.

namespace mutt::labrador {

enum class Root { Res, User, Engine };

struct VirtualPath {
    Root root = Root::Res;
    std::string relative;  // "sprites/hero.png"

    std::string toString() const;
};

// Refuses unknown prefixes, backslashes, empty parts, "." and "..", so that nothing outside the root can be reached.
Result<VirtualPath> parseVirtualPath(std::string_view text);

// ".png", in lower case. Empty if there is none.
std::string extensionOf(std::string_view path);

}  // namespace mutt::labrador
