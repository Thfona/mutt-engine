#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/collie/var.h"
#include "mutt/corgi/component.h"
#include "mutt/labrador/asset.h"
#include "mutt/poodle/clip.h"
#include "mutt/poodle/states.h"

namespace mutt::poodle {

// A frame with this event has begun. Sent to the object of the animator.
struct AnimationEvent {
    std::string name;
    labrador::AssetRef<Clip> clip;
};
// A clip without looping has ended. Sent to the object of the animator.
struct AnimationFinished {
    labrador::AssetRef<Clip> clip;
};

// Shows the frames of a clip with the SpriteRenderer of its object. See docs/specs/poodle.md §2 and §3.
class Animator final : public corgi::Component {
public:
    // With states, the clip of the current one.
    const labrador::AssetRef<Clip>& clip() const { return clip_; }
    // Shows another clip from its beginning. Whether it plays stays as it was. An error once states choose the clip.
    Result<void> setClip(labrador::AssetRef<Clip> clip);
    const labrador::AssetRef<AnimationStates>& states() const { return states_; }
    // Begins with the first state and the values in the file.
    void setStates(labrador::AssetRef<AnimationStates> states);
    bool playOnStart() const { return playOnStart_; }
    void setPlayOnStart(bool play) { playOnStart_ = play; }
    float speed() const { return speed_; }
    Result<void> setSpeed(float speed);
    // Empty means that the clip decides.
    const std::optional<bool>& loop() const { return loop_; }
    void setLoop(std::optional<bool> loop) { loop_ = loop; }

    Result<void> play(labrador::AssetRef<Clip> clip);
    void restart();
    void stop();
    bool isPlaying() const { return playing_; }

    // The name of the current state. Empty without states.
    const std::string& state() const { return state_; }
    // Changes a parameter of the states, which is a number, or true or false.
    Result<void> set(const std::string& parameter, const collie::Var& value);
    // Sets a trigger until a transition uses it, or until the transitions have been checked.
    Result<void> trigger(const std::string& parameter);

    // Moves on by the time that passes for the object, changes the state, and updates the sprite.
    void advance(float seconds);
    // Sends what happened in advance.
    void sendEvents();

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::Start; }
    void OnStart() override;

private:
    struct Happening {
        std::string event;  // empty for the end of the clip
        labrador::AssetRef<Clip> clip;
    };

    void begin();
    // Takes over new or changed states.
    void updateStates();
    void enter(std::size_t state);
    void changeState();
    void advanceClip(double seconds);
    // Notes the events of frames that begin after one time and not after the other.
    void passFrames(double after, double until);
    void show();
    Result<std::size_t> parameterOf(std::string_view name, bool isTrigger);

    labrador::AssetRef<Clip> clip_;
    labrador::AssetRef<AnimationStates> states_;
    bool playOnStart_ = true;
    float speed_ = 1.0f;
    std::optional<bool> loop_;
    double time_ = 0.0;
    bool playing_ = false;
    // Started since the last call of advance, so its first frame gets its full time.
    bool fresh_ = false;
    // The event of the first frame has been noted.
    bool begun_ = false;
    // A script has already decided whether the animation plays.
    bool controlled_ = false;
    bool changed_ = false;
    std::uint32_t shownVersion_ = 0;  // of the clip

    std::string state_;
    std::size_t stateIndex_ = 0;
    std::uint32_t statesVersion_ = 0;  // 0 before they are used
    // One for each value, to find them again after the file has changed.
    std::vector<AnimationStates::Parameter> parameters_;
    std::vector<Happening> happenings_;
};

}  // namespace mutt::poodle
