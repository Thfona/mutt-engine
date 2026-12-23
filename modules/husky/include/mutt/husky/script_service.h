#pragma once

#include <memory>
#include <string_view>

#include "mutt/collie/registry.h"
#include "mutt/corgi/world.h"

namespace mutt::husky {

class Runtime;

// Holds the Lua state of one world. Not visible to scripts.
class ScriptService final : public collie::Reflected {
public:
    explicit ScriptService(corgi::World& world);
    ~ScriptService() override;

    // Runs Lua code with the same rules as a script file. The name appears in messages.
    Result<void> run(std::string_view code, std::string_view name);

    Runtime& runtime() const { return *runtime_; }

private:
    std::unique_ptr<Runtime> runtime_;
};

}  // namespace mutt::husky
