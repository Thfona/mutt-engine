#include "mutt/poodle/animator.h"

#include <cmath>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/sprite_renderer.h"

namespace mutt::poodle {

void Animator::begin() {
    time_ = 0.0;
    fresh_ = true;
    changed_ = true;
}

void Animator::setClip(labrador::AssetRef<Clip> clip) {
    if (clip != clip_) {
        clip_ = std::move(clip);
        begin();
    }
}

Result<void> Animator::setSpeed(float speed) {
    if (!(speed >= 0.0f) || !std::isfinite(speed)) {
        return Error(ErrorCode::InvalidArgument, "the speed of an animation cannot be negative");
    }
    speed_ = speed;
    return {};
}

Result<void> Animator::play(labrador::AssetRef<Clip> clip) {
    if (!clip.slot()) {
        return Error(ErrorCode::InvalidArgument, "there is no clip to play");
    }
    controlled_ = true;
    const bool ended = !playing_ && clip_ && time_ >= clip_->duration();
    if (clip != clip_) {
        setClip(std::move(clip));
        playing_ = true;
    } else if (!ended) {
        playing_ = true;
    }
    return {};
}

void Animator::restart() {
    controlled_ = true;
    playing_ = true;
    begin();
}

void Animator::stop() {
    controlled_ = true;
    playing_ = false;
}

void Animator::OnStart() {
    if (!controlled_) {
        playing_ = playOnStart_;
        fresh_ = true;
    }
}

void Animator::advance(float seconds) {
    const Clip* clip = clip_.get();
    if (!clip) {
        playing_ = false;
        return;
    }
    if (playing_ && !fresh_) {
        const double duration = clip->duration();
        time_ += static_cast<double>(seconds) * static_cast<double>(speed_);
        if (time_ >= duration) {
            if (loop_.value_or(clip->loop())) {
                time_ = std::fmod(time_, duration);
            } else {
                time_ = duration;
                playing_ = false;
            }
        }
        changed_ = true;
    }
    fresh_ = false;
    if (!changed_) {
        return;  // leaves the sprite alone, so that others can change it
    }
    changed_ = false;
    auto* sprite = gameObject().getComponent<dalmatian::SpriteRenderer>();
    if (!sprite) {
        if (!warned_) {
            warned_ = true;
            MUTT_LOG_WARN("poodle", "\"{}\" has an Animator but no SpriteRenderer, so nothing is shown",
                          gameObject().name());
        }
        return;
    }
    if (sprite->sprite() != clip->texture()) {
        sprite->setSprite(clip->texture());
    }
    sprite->setRegion(clip->frameAt(time_).region);
}

}  // namespace mutt::poodle
