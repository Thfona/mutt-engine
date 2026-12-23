#pragma once

#include <string_view>

#include "mutt/collie/registry.h"
#include "mutt/collie/value.h"
#include "mutt/corgi/world.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::corgi {

// Implemented by everything that adds components, services, or per-frame work, including the C++ code of games.
// See docs/specs/mutt.md §2 for when each function is called.
class Module {
public:
    virtual ~Module() = default;
    virtual std::string_view name() const = 0;
    // The section of the project file that belongs to the module. Empty if it has no settings.
    virtual std::string_view projectSection() const { return {}; }
    virtual void registerTypes(collie::TypeRegistry&) {}
    virtual void registerLoaders(labrador::AssetManager&) {}
    // Receives an empty object if the section is missing. The editor calls it again when the user changes the settings.
    // They are for worlds that are created later.
    virtual Result<void> configure(const collie::Value&) { return {}; }
    virtual void addSystems(World&) {}
    virtual void shutdown() {}
};

}  // namespace mutt::corgi

namespace mutt {
using corgi::Module;
}  // namespace mutt
