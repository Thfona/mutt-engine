#pragma once

#include <span>

namespace mutt::husky {

// Something that Husky adds for scripts itself, because it depends on Lua or belongs to every object. Everything else
// comes from Collie's registry.
struct BuiltInMember {
    const char* owner;      // a global such as "World", a type such as "Vec2", or "" for a global function
    const char* name;
    const char* signature;  // such as "self:subscribe(event, handler)"
    const char* description;
};

std::span<const BuiltInMember> builtInMembers();

}  // namespace mutt::husky
