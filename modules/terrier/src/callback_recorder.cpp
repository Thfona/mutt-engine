#include "mutt/terrier/callback_recorder.h"

#include "mutt/corgi/world.h"

namespace mutt::terrier {
namespace {

using Lines = std::vector<std::string>;

// Gives the component access to the list, because components are created without arguments.
class RecorderService final : public collie::Reflected {
public:
    explicit RecorderService(std::shared_ptr<Lines> target) : lines(std::move(target)) {}
    std::shared_ptr<Lines> lines;
};

class RecorderComponent final : public corgi::Component {
protected:
    void OnCreate() override { record("OnCreate"); }
    void OnEnable() override { record("OnEnable"); }
    void OnStart() override { record("OnStart"); }
    void OnFixedUpdate(float) override { record("OnFixedUpdate"); }
    void OnUpdate(float) override { record("OnUpdate"); }
    void OnDisable() override { record("OnDisable"); }
    void OnDestroy() override { record("OnDestroy"); }

private:
    void record(const char* callback) {
        world().service<RecorderService>()->lines->push_back(gameObject().name() + " " + callback);
    }
};

class RecorderModule final : public corgi::Module {
public:
    explicit RecorderModule(std::shared_ptr<Lines> lines) : lines_(std::move(lines)) {}
    std::string_view name() const override { return "callback recorder"; }
    void registerTypes(collie::TypeRegistry& registry) override {
        registry.component<RecorderComponent>("CallbackRecorder");
    }
    void addSystems(corgi::World& world) override { world.addService<RecorderService>(lines_); }

private:
    std::shared_ptr<Lines> lines_;
};

}  // namespace

std::unique_ptr<corgi::Module> CallbackRecorder::module() {
    return std::make_unique<RecorderModule>(lines_);
}

void CallbackRecorder::recordPhases(corgi::World& world) {
    world.setPhaseObserver([lines = lines_](corgi::Phase phase) {
        lines->push_back("[" + std::string(corgi::phaseName(phase)) + "]");
    });
}

std::vector<std::string> CallbackRecorder::take() {
    return std::exchange(*lines_, {});
}

}  // namespace mutt::terrier
