#pragma once

#include <memory>
#include <span>
#include <string>

#include "mutt/corgi/component.h"
#include "mutt/labrador/asset.h"

namespace mutt::husky {

class Runtime;

// The text of a .lua file.
struct ScriptAsset {
    static constexpr const char* assetTypeName = "Script";
    using Decoded = std::string;
    std::string source;
};

// Runs a script file on an object. Every component has its own instance. See docs/specs/husky.md §1.
class Script final : public corgi::Component {
public:
    Script();
    ~Script() override;

    const labrador::AssetRef<ScriptAsset>& script() const { return script_; }
    // Refused once the script has started to run.
    Result<void> setScript(labrador::AssetRef<ScriptAsset> script);
    // Empty while a scene is only edited, because no script file is run then.
    std::span<const collie::Requirement> requirements() const override;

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

    labrador::AssetRef<ScriptAsset> script_;
    mutable std::unique_ptr<Instance> instance_;
};

}  // namespace mutt::husky
