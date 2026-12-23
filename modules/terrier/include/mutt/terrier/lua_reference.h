#pragma once

#include <string>

#include "mutt/collie/registry.h"

namespace mutt::terrier {

// The scripting reference as Markdown: everything that scripts can use, from the registry and from what Husky adds.
// The same registry always gives the same text.
std::string writeLuaReference(const collie::TypeRegistry& registry);

}  // namespace mutt::terrier
