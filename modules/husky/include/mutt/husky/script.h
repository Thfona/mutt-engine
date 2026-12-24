#pragma once

#include <map>
#include <memory>
#include <span>
#include <string>

#include "mutt/basenji/result.h"
#include "mutt/corgi/component.h"
#include "mutt/labrador/asset.h"

namespace mutt::husky {

class Runtime;
struct ScriptClass;

// The text of a .lua file.
struct ScriptAsset {
    static constexpr const char* assetTypeName = "Script";
    using Decoded = std::string;
    std::string source;
    labrador::AssetMemory memoryUse() const { return {.main = source.size()}; }
};

// Whether Lua can read a script. Nothing in it runs. The path is for the message.
Result<void> checkSyntax(const std::string& source, const std::string& path);

// Runs a script file on an object. Every component has its own instance. See docs/specs/husky.md §1.
class Script final : public corgi::Component {
public:
    Script();
    ~Script() override;

    const labrador::AssetRef<ScriptAsset>& script() const { return script_; }
    // Refused once the script has started to run.
    Result<void> setScript(labrador::AssetRef<ScriptAsset> script);
    std::span<const collie::Requirement> requirements() const override;
    // What the script declares. Empty if there is no script, or if it does not load.
    const collie::TypeInfo* ownProperties() const override;
    std::string problem() const override;

protected:
    corgi::Callbacks callbacks() const override;
    int executionOrder() const override;
    void OnCreate() override;
    void OnEnable() override;
    void OnStart() override;
    void OnFixedUpdate(float delta) override;
    void OnUpdate(float delta) override;
    void OnDisable() override;
    void OnDestroy() override;

private:
    friend class Runtime;
    struct Instance;

    // Loads the file and makes the instance if that has not happened. nullptr if the file does not load.
    const Instance* prepare() const;
    // What the file declares. nullptr if it does not load.
    const ScriptClass* scriptClass() const;

    // --- Values of the declared properties ---

    collie::Var value(const std::string& name) const;
    Result<void> setValue(const std::string& name, const collie::Var& given);
    // The last value that was set, or the default.
    collie::Var storedValue(const collie::Property& property) const;
    // Before the instance goes: takes over what the script changed without an assignment.
    void keepLiveValues();

    labrador::AssetRef<ScriptAsset> script_;
    // Those that differ from their defaults. They stay when the script is loaded again.
    std::map<std::string, collie::Var> values_;
    mutable std::unique_ptr<Instance> instance_;
};

}  // namespace mutt::husky
