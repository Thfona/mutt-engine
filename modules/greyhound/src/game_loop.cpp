#include "mutt/greyhound/game_loop.h"

#include <algorithm>
#include <cmath>
#include <variant>

#include "mutt/greyhound/time_service.h"

namespace mutt::greyhound {
namespace {

using corgi::Phase;

// A longer frame is treated as one of this length, for example after a breakpoint or a suspended computer.
constexpr double maximumDelta = 0.25;
// Frames are usually meant to match the fixed rate exactly. Without this, rounding would sometimes delay a step to the
// next frame.
constexpr double rounding = 1e-9;

}  // namespace

FrameResult GameLoop::runFrame(corgi::World& world, double elapsedSeconds) {
    MUTT_ASSERT_MAIN_THREAD();
    TimeService* service = world.service<TimeService>();
    GameService* game = world.service<GameService>();
    MUTT_ASSERT_MSG(service && game, "the world has no Time and Game services");
    FrameResult result;

    // Events are collected before the Input phase, where systems read them from the platform.
    for (const newfoundland::PlatformEvent& event : platform_.pumpEvents()) {
        result.quit = result.quit || std::holds_alternative<newfoundland::QuitEvent>(event);
    }

    const double elapsed = std::isfinite(elapsedSeconds) ? std::max(elapsedSeconds, 0.0) : 0.0;
    const double unscaled = std::min(elapsed, maximumDelta);
    const double fixedDelta = 1.0 / static_cast<double>(service->settings_.fixedRate);

    corgi::FrameTime& time = service->time_;
    time.paused = service->requestedPause_;
    const double delta = time.paused ? 0.0 : unscaled * static_cast<double>(service->timeScale_);
    time.unscaledDelta = static_cast<float>(unscaled);
    time.delta = static_cast<float>(delta);
    time.fixedDelta = static_cast<float>(fixedDelta);
    service->elapsed_ += delta;
    service->accumulator_ += delta;
    time.alpha = static_cast<float>(std::clamp(service->accumulator_ / fixedDelta, 0.0, 1.0));

    world.runPhase(Phase::Input, time);
    world.runPhase(Phase::Start, time);
    while (service->accumulator_ + rounding >= fixedDelta && result.fixedSteps < service->settings_.maxFixedSteps) {
        world.runPhase(Phase::FixedUpdate, time);
        world.runPhase(Phase::Physics, time);
        world.runPhase(Phase::PhysicsEvents, time);
        service->accumulator_ = std::max(service->accumulator_ - fixedDelta, 0.0);
        ++result.fixedSteps;
    }
    if (service->accumulator_ + rounding >= fixedDelta) {
        const double rest = std::fmod(service->accumulator_, fixedDelta);
        service->dropped_ += service->accumulator_ - rest;
        service->accumulator_ = rest;
    }
    time.alpha = static_cast<float>(std::clamp(service->accumulator_ / fixedDelta, 0.0, 1.0));

    for (const Phase phase : {Phase::Update, Phase::Animation, Phase::Camera, Phase::Structure, Phase::Render}) {
        world.runPhase(phase, time);
    }
    result.quit = result.quit || game->quitRequested();
    return result;
}

}  // namespace mutt::greyhound
