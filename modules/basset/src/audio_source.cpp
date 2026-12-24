#include "mutt/basset/audio_source.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::basset {
namespace {

Error invalid(std::string text) { return Error(ErrorCode::InvalidArgument, std::move(text)); }

Result<float> fadeOf(const std::optional<FadeOptions>& options) {
    const float fade = options ? options->fade.value_or(0.0f) : 0.0f;
    if (!(fade >= 0.0f) || !std::isfinite(fade)) {
        return invalid("a fade cannot take less than 0 seconds");
    }
    return fade;
}

}  // namespace

AudioService* AudioSource::service() const {
    // The registry asks a source without an object for its default values.
    return handle() ? world().service<AudioService>() : nullptr;
}

Result<void> AudioSource::setGroup(std::string group) {
    if (isPlaying() && !service()->hasGroup(group)) {
        return invalid(std::format("there is no audio group \"{}\"", group));
    }
    group_ = std::move(group);
    return {};
}

Result<void> AudioSource::setVolume(float volume) {
    if (!(volume >= 0.0f && volume <= 1.0f)) {
        return invalid("a volume must be from 0 to 1");
    }
    fade_.reset();
    volume_ = volume;
    return {};
}

Result<void> AudioSource::setPitch(float pitch) {
    if (!(pitch >= 0.25f && pitch <= 4.0f)) {
        return invalid("a pitch must be from 0.25 to 4");
    }
    pitch_ = pitch;
    return {};
}

Result<void> AudioSource::setMinDistance(float distance) {
    MUTT_TRY(checkDistance(distance));
    distance_.minDistance = distance;
    return {};
}

Result<void> AudioSource::setMaxDistance(float distance) {
    MUTT_TRY(checkDistance(distance));
    distance_.maxDistance = distance;
    return {};
}

Result<void> AudioSource::setPanStrength(float strength) {
    MUTT_TRY(checkPanStrength(strength));
    distance_.panStrength = strength;
    return {};
}

Result<void> AudioSource::play(const std::optional<FadeOptions>& options) {
    MUTT_TRY_ASSIGN(const float fade, fadeOf(options));
    if (!enabled() || !gameObject().activeInHierarchy() || isDestroyed()) {
        return invalid("a disabled AudioSource cannot play");
    }
    stopNow();
    if (AudioService* audio = service()) {
        MUTT_TRY_ASSIGN(voice_, audio->play(*this, fade));
    }
    return {};
}

Result<void> AudioSource::stop(const std::optional<FadeOptions>& options) {
    MUTT_TRY_ASSIGN(const float fade, fadeOf(options));
    if (AudioService* audio = service()) {
        audio->stop(voice_, fade);
    }
    return {};
}

void AudioSource::stopNow() {
    if (AudioService* audio = service()) {
        audio->stop(voice_, 0.0f);
    }
    voice_ = {};
}

void AudioSource::pause() {
    if (AudioService* audio = service()) {
        audio->setPaused(voice_, true);
    }
}

void AudioSource::resume() {
    if (AudioService* audio = service()) {
        audio->setPaused(voice_, false);
    }
}

Result<void> AudioSource::fadeTo(float volume, float seconds) {
    if (!(volume >= 0.0f && volume <= 1.0f)) {
        return invalid("a volume must be from 0 to 1");
    }
    if (!(seconds >= 0.0f) || !std::isfinite(seconds)) {
        return invalid("a fade cannot take less than 0 seconds");
    }
    if (seconds == 0.0f) {
        return setVolume(volume);
    }
    fade_ = Fade{.from = volume_, .to = volume, .seconds = seconds};
    return {};
}

void AudioSource::advance(float seconds) {
    if (!fade_) {
        return;
    }
    fade_->elapsed += seconds;
    const float part = std::min(fade_->elapsed / fade_->seconds, 1.0f);
    volume_ = std::lerp(fade_->from, fade_->to, part);
    if (part >= 1.0f) {
        fade_.reset();
    }
}

bool AudioSource::isPlaying() const {
    const AudioService* audio = service();
    return audio && audio->isPlaying(voice_);
}

double AudioSource::time() const {
    const AudioService* audio = service();
    return audio ? audio->time(voice_) : 0.0;
}

Result<void> AudioSource::setTime(double seconds) {
    if (!std::isfinite(seconds)) {
        return invalid("a time must be a number of seconds");
    }
    if (AudioService* audio = service()) {
        audio->setTime(voice_, seconds);
    }
    return {};
}

std::string AudioSource::problem() const {
    const AudioService* audio = service();
    if (audio && !audio->hasGroup(group_)) {
        return std::format("There is no audio group \"{}\".", group_);
    }
    return positional_ && distance_.maxDistance <= distance_.minDistance
               ? "The largest distance must be greater than the smallest one." : std::string();
}

void AudioSource::OnStart() {
    if (!playOnStart_ || isPlaying()) {
        return;
    }
    if (const auto result = play(); !result) {
        MUTT_LOG_ERROR("basset", "{}: {}", gameObject().name(), result.error().text());
    }
}

}  // namespace mutt::basset
