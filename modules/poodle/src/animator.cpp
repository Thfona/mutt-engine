#include "mutt/poodle/animator.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include "mutt/beagle/log.h"
#include "mutt/corgi/events.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/sprite_renderer.h"

namespace mutt::poodle {
namespace {

using Parameter = AnimationStates::Parameter;

constexpr int transitionsPerFrame = 8;
// Bounds the work for a very short clip that a frame passes very often.
constexpr double passesPerFrame = 100.0;

}  // namespace

void Animator::begin() {
    time_ = 0.0;
    fresh_ = true;
    begun_ = false;
    changed_ = true;
}

Result<void> Animator::setClip(labrador::AssetRef<Clip> clip) {
    if (statesVersion_ != 0 && states_) {
        return Error(ErrorCode::Unsupported, "the states of this animator choose its clip");
    }
    if (clip != clip_) {
        clip_ = std::move(clip);
        begin();
    }
    return {};
}

void Animator::setStates(labrador::AssetRef<AnimationStates> states) {
    if (states == states_) {
        return;
    }
    states_ = std::move(states);
    statesVersion_ = 0;
    parameters_.clear();
    state_.clear();
}

Result<void> Animator::setSpeed(float speed) {
    if (!(speed >= 0.0f) || !std::isfinite(speed)) {
        return Error(ErrorCode::InvalidArgument, "the speed of an animation cannot be negative");
    }
    speed_ = speed;
    return {};
}

Result<void> Animator::play(labrador::AssetRef<Clip> clip) {
    if (states_.slot()) {
        return Error(ErrorCode::Unsupported, "the states of this animator choose its clip. Use set or trigger");
    }
    if (!clip.slot()) {
        return Error(ErrorCode::InvalidArgument, "there is no clip to play");
    }
    controlled_ = true;
    const bool ended = !playing_ && clip_ && time_ >= clip_->duration();
    if (clip != clip_) {
        clip_ = std::move(clip);
        begin();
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

// --- States ------------------------------------------------------------------------------------------------------

void Animator::updateStates() {
    if (!states_ || statesVersion_ == states_.version()) {
        return;
    }
    const bool isFirst = statesVersion_ == 0;
    statesVersion_ = states_.version();
    // Values stay after the file has changed, if the parameter is still there.
    const auto before = std::exchange(parameters_, states_->parameters());
    for (Parameter& parameter : parameters_) {
        const auto it = std::ranges::find(before, parameter.name, &Parameter::name);
        if (it != before.end() && it->kind == parameter.kind) {
            parameter.value = it->value;
        }
    }
    const auto same = states_->findState(state_);
    if (isFirst || !same) {
        const bool plays = playing_;
        enter(states_->start());
        playing_ = plays || !isFirst;
    } else {
        stateIndex_ = *same;
        if (const auto& clip = states_->states()[*same].clip; clip != clip_) {
            enter(*same);
        }
    }
}

void Animator::enter(std::size_t state) {
    stateIndex_ = state;
    state_ = states_->states()[state].name;
    clip_ = states_->states()[state].clip;
    playing_ = true;
    begin();
}

void Animator::changeState() {
    for (int i = 0; i < transitionsPerFrame; ++i) {
        const bool ended = clip_ && !playing_ && time_ >= clip_->duration();
        const auto applies = [&](const AnimationStates::Transition& transition) {
            const bool fromHere = transition.from ? *transition.from == stateIndex_ : transition.to != stateIndex_;
            return fromHere && (!transition.atEnd || ended) &&
                   std::ranges::all_of(transition.when, [&](const AnimationStates::Condition& condition) {
                       return condition.holds(parameters_[condition.parameter].value);
                   });
        };
        const auto it = std::ranges::find_if(states_->transitions(), applies);
        if (it == states_->transitions().end()) {
            break;
        }
        for (const AnimationStates::Condition& condition : it->when) {
            if (parameters_[condition.parameter].kind == Parameter::Kind::Trigger) {
                parameters_[condition.parameter].value = 0.0;
            }
        }
        enter(it->to);
    }
    for (Parameter& parameter : parameters_) {
        if (parameter.kind == Parameter::Kind::Trigger) {
            parameter.value = 0.0;
        }
    }
}

Result<std::size_t> Animator::parameterOf(std::string_view name, bool isTrigger) {
    updateStates();
    const auto it = std::ranges::find(parameters_, name, &Parameter::name);
    if (it == parameters_.end()) {
        return Error(ErrorCode::NotFound, states_.slot() ? std::format("the states have no parameter called \"{}\"", name)
                                                         : std::string("the animator has no states"));
    }
    if ((it->kind == Parameter::Kind::Trigger) != isTrigger) {
        return Error(ErrorCode::InvalidArgument,
                     isTrigger ? std::format("\"{}\" is not a trigger. Use set", name)
                               : std::format("\"{}\" is a trigger. Use trigger", name));
    }
    return static_cast<std::size_t>(it - parameters_.begin());
}

Result<void> Animator::set(const std::string& parameter, const collie::Var& value) {
    if (states_.slot() && !states_) {
        return {};  // reported when the file was loaded
    }
    MUTT_TRY_ASSIGN(const std::size_t index, parameterOf(parameter, false));
    Parameter& target = parameters_[index];
    if (target.kind == Parameter::Kind::Bool) {
        const bool* given = value.get<bool>();
        if (!given) {
            return Error(ErrorCode::InvalidArgument, std::format("\"{}\" must be true or false", parameter));
        }
        target.value = *given ? 1.0 : 0.0;
        return {};
    }
    const double* number = value.get<double>();
    const std::int64_t* whole = value.get<std::int64_t>();
    if (!whole && !(number && std::isfinite(*number))) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" must be a number", parameter));
    }
    target.value = whole ? static_cast<double>(*whole) : *number;
    return {};
}

Result<void> Animator::trigger(const std::string& parameter) {
    if (states_.slot() && !states_) {
        return {};
    }
    MUTT_TRY_ASSIGN(const std::size_t index, parameterOf(parameter, true));
    parameters_[index].value = 1.0;
    return {};
}

// --- Time --------------------------------------------------------------------------------------------------------

void Animator::advance(float seconds) {
    updateStates();
    advanceClip(static_cast<double>(seconds));
    if (states_) {
        changeState();
    }
    // Starting a clip sends the event of its first frame.
    if (const Clip* clip = clip_.get(); clip && playing_ && !begun_) {
        begun_ = true;
        passFrames(-1.0, 0.0);
    }
    fresh_ = false;
    show();
}

void Animator::advanceClip(double seconds) {
    const Clip* clip = clip_.get();
    if (!clip) {
        playing_ = false;
        return;
    }
    if (!playing_ || fresh_) {
        return;
    }
    double speed = static_cast<double>(speed_);
    if (states_ && states_->states()[stateIndex_].speedFrom) {
        speed *= std::max(parameters_[*states_->states()[stateIndex_].speedFrom].value, 0.0);
    }
    const double duration = clip->duration();
    double after = time_;
    time_ += seconds * speed;
    changed_ = true;
    if (time_ >= duration && loop_.value_or(clip->loop())) {
        if (time_ >= duration * passesPerFrame) {
            time_ = std::fmod(time_, duration) + duration * (passesPerFrame - 1.0);
        }
        while (time_ >= duration) {
            passFrames(after, duration);
            time_ -= duration;
            after = -1.0;
        }
    }
    passFrames(after, time_);
    if (time_ >= duration) {
        time_ = duration;
        playing_ = false;
        happenings_.push_back({{}, clip_});
    }
}

void Animator::passFrames(double after, double until) {
    double start = 0.0;
    for (const Clip::Frame& frame : clip_->frames()) {
        if (start > until) {
            return;
        }
        if (start > after && !frame.event.empty()) {
            happenings_.push_back({frame.event, clip_});
        }
        start = frame.end;
    }
}

void Animator::show() {
    const Clip* clip = clip_.get();
    if (!clip) {
        return;
    }
    if (shownVersion_ != clip_.version()) {
        shownVersion_ = clip_.version();
        changed_ = true;
    }
    if (!changed_) {
        return;  // leaves the sprite alone, so that others can change it
    }
    changed_ = false;
    auto* sprite = gameObject().getComponent<dalmatian::SpriteRenderer>();
    if (!sprite) {
        return;  // only while the object is being destroyed, because an Animator requires one
    }
    if (sprite->sprite() != clip->texture()) {
        sprite->setSprite(clip->texture());
    }
    sprite->setRegion(clip->frameAt(time_).region);
}

void Animator::sendEvents() {
    for (Happening& happening : std::exchange(happenings_, {})) {
        if (!isActive()) {
            return;  // a handler has disabled or destroyed it
        }
        if (happening.event.empty()) {
            gameObject().events().emit(AnimationFinished{std::move(happening.clip)});
        } else {
            gameObject().events().emit(AnimationEvent{std::move(happening.event), std::move(happening.clip)});
        }
    }
}

}  // namespace mutt::poodle
