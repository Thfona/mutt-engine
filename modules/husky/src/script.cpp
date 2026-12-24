#include "mutt/husky/script.h"

#include "mutt/corgi/world.h"
#include "mutt/husky/script_service.h"
#include "runtime.h"

namespace mutt::husky {

Script::Script() = default;
Script::~Script() = default;

Result<void> Script::setScript(labrador::AssetRef<ScriptAsset> script) {
    if (instance_ && script != script_) {
        return Error(ErrorCode::Unsupported, "the script of a component cannot change once it runs");
    }
    // The values belong to what the old script declared.
    if (script.path() != script_.path()) {
        values_.clear();
    }
    script_ = std::move(script);
    return {};
}

std::span<const collie::Requirement> Script::requirements() const {
    const ScriptClass* type = scriptClass();
    return type ? std::span<const collie::Requirement>(type->requirements) : std::span<const collie::Requirement>();
}

std::string Script::problem() const {
    return script_ && !scriptClass() ? script_.path() + " has a mistake and does not run. The log has the details."
                                     : std::string();
}

const ScriptClass* Script::scriptClass() const {
    if (instance_) {
        return instance_->type.get();
    }
    const ScriptService* service = world().service<ScriptService>();
    return service && script_ ? service->runtime().classFor(script_.path()) : nullptr;
}

const Script::Instance* Script::prepare() const {
    if (!instance_ && !world().isEditMode()) {
        if (const ScriptService* service = world().service<ScriptService>()) {
            instance_ = service->runtime().instantiate(*this);
        }
    }
    return instance_.get();
}

corgi::Callbacks Script::callbacks() const {
    const Instance* instance = prepare();
    return instance ? instance->type->callbacks : corgi::Callbacks::None;
}

int Script::executionOrder() const {
    const Instance* instance = prepare();
    return instance ? instance->type->executionOrder : 0;
}

namespace {
Runtime& runtimeOf(const Script& script) { return script.world().service<ScriptService>()->runtime(); }
}  // namespace

// Each is only called if the script has the callback.
void Script::OnCreate() { runtimeOf(*this).call(*this, *instance_, Callback::Create); }
void Script::OnEnable() { runtimeOf(*this).call(*this, *instance_, Callback::Enable); }
void Script::OnStart() { runtimeOf(*this).call(*this, *instance_, Callback::Start); }
void Script::OnFixedUpdate(float delta) { runtimeOf(*this).call(*this, *instance_, Callback::FixedUpdate, delta); }
void Script::OnUpdate(float delta) { runtimeOf(*this).call(*this, *instance_, Callback::Update, delta); }
void Script::OnDisable() { runtimeOf(*this).call(*this, *instance_, Callback::Disable); }
void Script::OnDestroy() { runtimeOf(*this).call(*this, *instance_, Callback::Destroy); }

}  // namespace mutt::husky
