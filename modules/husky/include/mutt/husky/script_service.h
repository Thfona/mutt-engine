#pragma once

#include <chrono>
#include <memory>
#include <span>
#include <string>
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

    // Runs a script file that has not run yet, and returns what is wrong with what it declares, such as its properties.
    // Unavailable if it does not run. That need not be a mistake, because the file may need something that only exists in
    // the game. A file that declares no callbacks and that no object uses may be for other
    // scripts, and can contain anything.
    Result<void> check(const std::string& path, bool isUsed);

    // Runs script files again that have changed, such as res://scripts/player.lua, and every script that uses them. The
    // asset manager must have loaded the new text. Running scripts start over and keep the values of their properties.
    // In edit mode, only the properties change. If a file does not load, the error is logged, and everything stays as it
    // was. Between frames only. Returns whether everything loaded. See docs/specs/husky.md §6.2.
    bool reload(std::span<const std::string> paths);

    // Stops a call into Lua that takes longer than this, so that an endless loop does not freeze the program. 0 turns it
    // off. Until this is called, development builds stop one after 5 seconds, and release builds never do. See
    // docs/specs/husky.md §6.3.
    void setTimeLimit(std::chrono::milliseconds limit);

    Runtime& runtime() const { return *runtime_; }

private:
    std::unique_ptr<Runtime> runtime_;
};

}  // namespace mutt::husky
