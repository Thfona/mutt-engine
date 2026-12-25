#pragma once

#include <string>

#include "mutt/collie/registry.h"
#include "mutt/collie/value.h"
#include "mutt/corgi/world.h"

// Turns what the engine knows into data that an assistant can read.

namespace mutt::kelpie {

// A value as an assistant sees it: assets are paths, and references name what they lead to.
collie::Value describeValue(const corgi::World& world, const collie::PropertyType& type, const collie::Var& value);
// Every component of an object with its properties. Those that are not saved only have a meaning in a running game.
collie::Array describeComponents(const corgi::GameObject& object, bool isRunning);
// The name of a component in a list. That of a script has its file.
std::string titleOf(const corgi::Component& component);

// Properties, methods, and events of a type.
collie::Object describeType(const collie::TypeRegistry& registry, const collie::TypeInfo& type);

}  // namespace mutt::kelpie
