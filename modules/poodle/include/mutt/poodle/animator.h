#pragma once

#include <optional>

#include "mutt/corgi/component.h"
#include "mutt/labrador/asset.h"
#include "mutt/poodle/clip.h"

namespace mutt::poodle {

// Shows the frames of a clip with the SpriteRenderer of its object. See docs/specs/poodle.md §2.
class Animator final : public corgi::Component {
public:
    const labrador::AssetRef<Clip>& clip() const { return clip_; }
    // Shows another clip from its beginning. Whether it plays stays as it was.
    void setClip(labrador::AssetRef<Clip> clip);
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

    // Moves on by the time that passes for the object, and updates the sprite.
    void advance(float seconds);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::Start; }
    void OnStart() override;

private:
    void begin();

    labrador::AssetRef<Clip> clip_;
    bool playOnStart_ = true;
    float speed_ = 1.0f;
    std::optional<bool> loop_;
    double time_ = 0.0;
    bool playing_ = false;
    // Started since the last call of advance, so its first frame gets its full time.
    bool fresh_ = false;
    // A script has already decided whether the animation plays.
    bool controlled_ = false;
    bool changed_ = false;
    std::uint32_t shownVersion_ = 0;  // of the clip
};

}  // namespace mutt::poodle
