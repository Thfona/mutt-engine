#include "mutt/greyhound/game_loop.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <variant>

#include "mutt/beagle/profiler.h"
#include "mutt/beagle/statistics.h"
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

FrameResult GameLoop::update(corgi::World& world, double elapsedSeconds) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_STAT_TIME("greyhound/frame");
    TimeService* service = world.service<TimeService>();
    GameService* game = world.service<GameService>();
    MUTT_ASSERT_MSG(service && game, "the world has no Time and Game services");
    FrameResult result;
    world.setSuspended(suspended_);
    const bool step = std::exchange(stepRequested_, false) && suspended_;
    if (suspended_ && !step) {
        // Events stay in the platform until a frame can use them.
        result.quit = game->quitRequested();
        return result;
    }

    // Events are collected before the Input phase, where systems read them from the platform.
    const bool wasUnfocused = service->unfocused_;
    const auto events = [&] {
        MUTT_PROFILE_SCOPE("Window events");
        return platform_.pumpEvents();
    }();
    for (const newfoundland::PlatformEvent& event : events) {
        result.quit = result.quit || std::holds_alternative<newfoundland::QuitEvent>(event);
        if (const auto* focus = std::get_if<newfoundland::WindowFocusEvent>(&event)) {
            service->unfocused_ = !focus->focused;
        }
    }

    const double fixedDelta = 1.0 / static_cast<double>(service->settings_.fixedRate);
    const double elapsed = std::isfinite(elapsedSeconds) ? std::max(elapsedSeconds, 0.0) : 0.0;
    const double unscaled = step ? fixedDelta : std::min(elapsed, maximumDelta);

    corgi::FrameTime& time = service->time_;
    time.paused = service->requestedPause_ || (service->unfocused_ && service->settings_.pauseWhenUnfocused);
    const double scale = step ? 1.0 : static_cast<double>(service->timeScale_);
    const double delta = time.paused ? 0.0 : unscaled * scale;
    time.unscaledDelta = static_cast<float>(unscaled);
    time.delta = static_cast<float>(delta);
    time.fixedDelta = static_cast<float>(fixedDelta);
    service->elapsed_ += delta;
    if (!step) {
        service->accumulator_ += delta;
    }
    time.alpha = static_cast<float>(std::clamp(service->accumulator_ / fixedDelta, 0.0, 1.0));

    world.runPhase(Phase::Input, time);
    if (service->unfocused_ != wasUnfocused) {
        world.events().emit(FocusChanged{!service->unfocused_});
    }
    world.runPhase(Phase::Start, time);
    const auto runFixedStep = [&] {
        world.runPhase(Phase::FixedUpdate, time);
        world.runPhase(Phase::Physics, time);
        world.runPhase(Phase::PhysicsEvents, time);
        ++result.fixedSteps;
    };
    if (step && !time.paused) {
        runFixedStep();
    }
    while (!step && service->accumulator_ + rounding >= fixedDelta &&
           result.fixedSteps < service->settings_.maxFixedSteps) {
        runFixedStep();
        service->accumulator_ = std::max(service->accumulator_ - fixedDelta, 0.0);
    }
    if (service->accumulator_ + rounding >= fixedDelta) {
        const double rest = std::fmod(service->accumulator_, fixedDelta);
        service->dropped_ += service->accumulator_ - rest;
        MUTT_STAT_SECONDS("greyhound/droppedTime", service->accumulator_ - rest);
        service->accumulator_ = rest;
    }
    MUTT_STAT_COUNT("greyhound/fixedSteps", result.fixedSteps);
    time.alpha = static_cast<float>(std::clamp(service->accumulator_ / fixedDelta, 0.0, 1.0));

    for (const Phase phase : {Phase::Update, Phase::Animation, Phase::Camera, Phase::Structure}) {
        world.runPhase(phase, time);
    }
    result.quit = result.quit || game->quitRequested();
    return result;
}

void GameLoop::draw(corgi::World& world) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_STAT_TIME("greyhound/frame");
    world.runPhase(Phase::Render, world.service<TimeService>()->time_);
}

}  // namespace mutt::greyhound
