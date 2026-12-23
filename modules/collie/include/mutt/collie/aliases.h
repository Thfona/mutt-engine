#pragma once

#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>

#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"

// Old names that a section of the project file still accepts, such as those of renamed layers (DEC-048).
// See docs/specs/mutt.md §6.

namespace mutt::collie {

// From an old name to the current one.
using Aliases = std::map<std::string, std::string, std::less<>>;

// Takes the "aliases" out of a section, so that the rest can be read as a struct. Empty if there are none.
Result<Aliases> takeAliases(Object& section);
// An alias must lead to one of the names, and cannot be one itself.
Result<void> checkAliases(const Aliases& aliases, std::span<const std::string> names);
// The name itself if it is not an alias.
const std::string& currentName(const Aliases& aliases, const std::string& name);

}  // namespace mutt::collie
