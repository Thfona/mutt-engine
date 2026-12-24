#include "mutt/shepherd/play_session.h"

#include <utility>

#include "mutt/dalmatian/rendering_service.h"
#include "mutt/shepherd/document.h"

namespace mutt::shepherd {

PlaySession::PlaySession(Engine& engine) : SceneObjects(engine.createWorld(corgi::WorldMode::Play)), engine_(engine) {
    engine_.loop().resume();
}

PlaySession::~PlaySession() { engine_.loop().resume(); }

Result<std::unique_ptr<PlaySession>> PlaySession::playScene(Engine& engine, const Document& document) {
    MUTT_TRY_ASSIGN(const std::string text, document.sceneText());
    std::unique_ptr<PlaySession> session(new PlaySession(engine));
    MUTT_TRY(session->world().loadSceneText(text, document.scenePath()));
    return session;
}

Result<std::unique_ptr<PlaySession>> PlaySession::playProject(Engine& engine) {
    const std::string& scene = engine.project().startScene;
    if (scene.empty()) {
        return Error(ErrorCode::NotFound, "the project file has no startScene");
    }
    std::unique_ptr<PlaySession> session(new PlaySession(engine));
    MUTT_TRY(session->world().loadScene(scene));
    return session;
}

void PlaySession::setTarget(const dalmatian::RenderTarget& target) {
    world().service<dalmatian::RenderingService>()->setTarget(target);
}

bool PlaySession::update(double elapsedSeconds) {
    if (counting_) {
        statistics_.endFrame();
    }
    const bool stepping = std::exchange(stepping_, false);
    counting_ = !isSuspended() || stepping;
    if (counting_ && profiler_) {
        profiler_->nextFrame();
    }
    const beagle::StatisticsScope scope(counting_ ? &statistics_ : nullptr);
    const beagle::ProfilerScope recording(counting_ ? profiler_ : nullptr);
    return !engine_.loop().update(world(), elapsedSeconds).quit;
}

void PlaySession::draw() {
    const beagle::StatisticsScope scope(counting_ ? &statistics_ : nullptr);
    const beagle::ProfilerScope recording(counting_ ? profiler_ : nullptr);
    engine_.loop().draw(world());
}

void PlaySession::step() {
    stepping_ = isSuspended();
    engine_.loop().step();
}

void PlaySession::setSuspended(bool suspended) {
    if (suspended) {
        engine_.loop().suspend();
    } else {
        engine_.loop().resume();
    }
}

}  // namespace mutt::shepherd
