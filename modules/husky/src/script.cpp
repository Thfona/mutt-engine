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
    script_ = std::move(script);
    return {};
}

const Script::Instance* Script::prepare() const {
    if (!instance_) {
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
void Script::OnCreate() { runtimeOf(*this).call(*instance_, Callback::Create); }
void Script::OnEnable() { runtimeOf(*this).call(*instance_, Callback::Enable); }
void Script::OnStart() { runtimeOf(*this).call(*instance_, Callback::Start); }
void Script::OnFixedUpdate(float delta) { runtimeOf(*this).call(*instance_, Callback::FixedUpdate, delta); }
void Script::OnUpdate(float delta) { runtimeOf(*this).call(*instance_, Callback::Update, delta); }
void Script::OnDisable() { runtimeOf(*this).call(*instance_, Callback::Disable); }
void Script::OnDestroy() { runtimeOf(*this).call(*instance_, Callback::Destroy); }

}  // namespace mutt::husky
