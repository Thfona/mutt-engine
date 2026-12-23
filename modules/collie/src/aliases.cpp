#include "mutt/collie/aliases.h"

#include <algorithm>
#include <format>

namespace mutt::collie {

Result<Aliases> takeAliases(Object& section) {
    Aliases aliases;
    const Value* entry = section.find("aliases");
    if (!entry) {
        return aliases;
    }
    const Object* names = entry->asObject();
    if (!names) {
        return Error(ErrorCode::InvalidData, "aliases must be an object");
    }
    for (const auto& [old, current] : *names) {
        if (!current.asString()) {
            return Error(ErrorCode::InvalidData, std::format("the alias \"{}\" must lead to a name", old));
        }
        aliases.insert_or_assign(old, *current.asString());
    }
    section.erase("aliases");
    return aliases;
}

Result<void> checkAliases(const Aliases& aliases, std::span<const std::string> names) {
    for (const auto& [old, current] : aliases) {
        if (std::ranges::find(names, old) != names.end()) {
            return Error(ErrorCode::InvalidData, std::format("the alias \"{}\" is also the name of a layer", old));
        }
        if (std::ranges::find(names, current) == names.end()) {
            return Error(ErrorCode::InvalidData,
                         std::format("the alias \"{}\" leads to \"{}\", which does not exist", old, current));
        }
    }
    return {};
}

const std::string& currentName(const Aliases& aliases, const std::string& name) {
    const auto it = aliases.find(name);
    return it != aliases.end() ? it->second : name;
}

}  // namespace mutt::collie
