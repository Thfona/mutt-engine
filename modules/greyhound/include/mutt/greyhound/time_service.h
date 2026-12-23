#pragma once

#include "mutt/basenji/result.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/world.h"

namespace mutt::greyhound {

// The "time" section of the project file.
struct TimeSettings {
    float fixedRate = 60.0f;  // steps per second
    int maxFixedSteps = 8;    // per frame
    bool pauseWhenUnfocused = false;
};

// Sent on the world channel.
struct FocusChanged {
    bool focused = true;
};

// What scripts know as Time. There is one per world.
class TimeService final : public collie::Reflected {
public:
    explicit TimeService(TimeSettings settings) : settings_(settings) {}

    float delta() const { return time_.delta; }
    float unscaledDelta() const { return time_.unscaledDelta; }
    float fixedDelta() const { return 1.0f / settings_.fixedRate; }
    // Game time since the first scene started.
    double elapsed() const { return elapsed_; }
    float timeScale() const { return timeScale_; }
    // Refuses negative values, infinity, and NaN. Applies from the next frame.
    Result<void> setTimeScale(float scale);
    // Whether the current frame is paused.
    bool paused() const { return time_.paused; }
    // Takes effect at the start of the next frame, so that a frame is never half paused. A pause because the window has
    // lost the focus is separate from this one.
    void setPaused(bool paused) { requestedPause_ = paused; }

    const TimeSettings& settings() const { return settings_; }
    // Time that was not simulated because the game could not keep up.
    double droppedTime() const { return dropped_; }

private:
    friend class GameLoop;

    TimeSettings settings_;
    corgi::FrameTime time_;
    double accumulator_ = 0.0;
    double elapsed_ = 0.0;
    double dropped_ = 0.0;
    float timeScale_ = 1.0f;
    bool requestedPause_ = false;
    bool unfocused_ = false;
};

// What scripts know as Game.
class GameService final : public collie::Reflected {
public:
    // Ends the game after the current frame.
    void quit() { quit_ = true; }
    bool quitRequested() const { return quit_; }

private:
    bool quit_ = false;
};

}  // namespace mutt::greyhound
