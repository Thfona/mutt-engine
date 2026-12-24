#include "mutt/dalmatian/particle_emitter.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <limits>
#include <numbers>

#include "mutt/basenji/id.h"
#include "mutt/corgi/game_object.h"

namespace mutt::dalmatian {
namespace {

// SplitMix64.
std::uint64_t mixed(std::uint64_t value) {
    value += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return value ^ (value >> 31);
}

// What a particle picks depends only on the seed and its number, and not on the particles before it.
class Dice {
public:
    Dice(std::uint64_t seed, std::uint64_t number) : state_(mixed(seed ^ mixed(number))) {}
    std::uint32_t bits() { return static_cast<std::uint32_t>((state_ = mixed(state_)) >> 32); }
    float part() { return static_cast<float>(bits() >> 8) / 16777216.0f; }  // from 0 to almost 1
    float between(Vec2 range) { return range.x + (range.y - range.x) * part(); }

private:
    std::uint64_t state_;
};

}  // namespace

void ParticleEmitter::setLifetime(Vec2 seconds) {
    constexpr float least = 0.001f;
    lifetime_ = {std::max(seconds.x, least), std::max(seconds.y, least)};
}

Result<void> ParticleEmitter::setColors(std::vector<Color> colors) {
    if (colors.empty() || colors.size() > mostColors) {
        return Error(ErrorCode::InvalidArgument, std::format("there must be 1 to {} colours", mostColors));
    }
    colors_ = std::move(colors);
    return {};
}

void ParticleEmitter::setSpace(ParticleSpace space) {
    if (space != space_) {
        space_ = space;
        clear();
    }
}

void ParticleEmitter::setRate(float rate) {
    if (rate_ > 0.0f && rate > 0.0f) {
        nextParticle_ = time_ + (nextParticle_ - time_) * static_cast<double>(rate_) / static_cast<double>(rate);
    } else {
        nextParticle_ = time_;
    }
    rate_ = rate;
}

void ParticleEmitter::setDuration(float seconds) {
    const float before = std::exchange(duration_, std::max(seconds, 0.01f));
    nextBurst_ = time_ + (nextBurst_ - time_) * static_cast<double>(duration_) / static_cast<double>(before);
}

// Without any speed left, the formula of the path would not work.
void ParticleEmitter::setDrag(float drag) { drag_ = std::clamp(drag, 0.0f, 0.999f); }

void ParticleEmitter::OnStart() {
    if (playOnStart_) {
        play();
    }
}

void ParticleEmitter::play() {
    starting_ = true;
    emitting_ = false;
}

void ParticleEmitter::stop() {
    starting_ = false;
    emitting_ = false;
}

void ParticleEmitter::emit(int count) { wanted_ += std::clamp(count, 0, mostParticles - std::min(wanted_, mostParticles)); }

void ParticleEmitter::clear() {
    particles_.clear();
    deaths_.clear();
    wanted_ = 0;
}

void ParticleEmitter::rollDice() {
    number_ = 0;
    dice_ = seed_ != 0 ? static_cast<std::uint64_t>(seed_) : Id64::random().value;
}

void ParticleEmitter::add(double birth, const Affine2& matrix) {
    const std::uint64_t number = number_++;
    // Counts those that live at this moment, and not at the end of the frame, or the frame rate would matter.
    while (!deaths_.empty() && deaths_.front() <= birth) {
        std::ranges::pop_heap(deaths_, std::greater());
        deaths_.pop_back();
    }
    if (deaths_.size() >= static_cast<std::size_t>(maxParticles_)) {
        return;
    }
    Dice dice(*dice_, number);
    const float width = dice.part() - 0.5f;
    const float height = dice.part();
    Vec2 place;
    if (shape_ == EmitterShape::Box) {
        place = {width * shapeSize_.x, (height - 0.5f) * shapeSize_.y};
    } else if (shape_ == EmitterShape::Circle) {
        // The root spreads them evenly, instead of more in the middle.
        const float angle = width * 2.0f * std::numbers::pi_v<float>;
        const float distance = std::sqrt(height) * 0.5f;
        place = {std::cos(angle) * distance * shapeSize_.x, std::sin(angle) * distance * shapeSize_.y};
    }
    const float angle = toRadians(direction_ + (dice.part() - 0.5f) * spread_);
    const float speed = dice.between(speed_);
    Particle particle{.position = place,
                      .velocity = Vec2{std::cos(angle), std::sin(angle)} * speed,
                      .birth = birth,
                      .lifetime = dice.between(lifetime_),
                      .size = dice.between(size_),
                      .rotation = dice.between(rotation_),
                      .spin = dice.between(spin_),
                      .choice = dice.bits()};
    if (space_ == ParticleSpace::World) {
        // From here on, the object does not matter any more, so its turn and its scale are part of the particle.
        particle.position = matrix.transformPoint(place);
        particle.velocity = matrix.transformVector(particle.velocity);
        particle.size *= std::sqrt(std::abs(matrix.determinant()));
        particle.rotation += toDegrees(std::atan2(matrix.xAxis.y, matrix.xAxis.x));
    }
    particles_.push_back(particle);
    deaths_.push_back(particle.death());
    std::ranges::push_heap(deaths_, std::greater());
}

void ParticleEmitter::emitUntilNow(const Affine2& matrix, float seconds) {
    // Between two frames, the object moves on a straight line.
    const auto matrixAt = [&](double time) {
        Affine2 result = matrix;
        const float part = seconds > 0.0f ? static_cast<float>((time_ - time) / static_cast<double>(seconds)) : 0.0f;
        result.translation = matrix.translation + (lastPosition_ - matrix.translation) * std::clamp(part, 0.0f, 1.0f);
        return result;
    };
    constexpr double never = std::numeric_limits<double>::infinity();
    const double end = loop_ ? never : start_ + static_cast<double>(duration_);
    for (;;) {
        const double burst = burst_ > 0 && nextBurst_ < end ? nextBurst_ : never;
        const double next = rate_ > 0.0f && nextParticle_ < end ? nextParticle_ : never;
        const double time = std::min(burst, next);
        if (time > time_) {
            break;
        }
        const Affine2 place = matrixAt(time);
        if (burst <= next) {
            nextBurst_ = loop_ ? nextBurst_ + static_cast<double>(duration_) : never;
            for (int i = 0; i < burst_; ++i) {
                add(time, place);
            }
        } else {
            nextParticle_ += 1.0 / static_cast<double>(rate_);
            add(time, place);
        }
    }
    emitting_ = time_ < end;
}

void ParticleEmitter::advance(float seconds, float alpha) {
    if (!isAlive()) {
        return;
    }
    time_ += static_cast<double>(seconds);
    const Affine2 matrix = transform().renderMatrix(alpha);
    if (starting_ || teleports_ != transform().teleportCount()) {
        teleports_ = transform().teleportCount();
        lastPosition_ = matrix.translation;
    }
    if (starting_) {
        starting_ = false;
        emitting_ = true;
        start_ = nextParticle_ = nextBurst_ = time_;
        rollDice();
    } else if (!dice_) {
        rollDice();
    }
    if (emitting_) {
        emitUntilNow(matrix, seconds);
    }
    for (; wanted_ > 0; --wanted_) {
        add(time_, matrix);
    }
    lastPosition_ = matrix.translation;
    std::erase_if(particles_, [&](const Particle& particle) { return particle.death() <= time_; });
    wasAlive_ = true;
}

void ParticleEmitter::sendEvents() {
    if (wasAlive_ && !isAlive()) {
        wasAlive_ = false;
        if (!loop_) {
            gameObject().events().emit(ParticlesFinished{handle()});
        }
    }
}

Rect ParticleEmitter::draw(const Texture* texture, const Affine2& matrix, std::vector<SpriteInstance>& sprites) const {
    if (particles_.empty()) {
        return {};
    }
    // Each region as a sprite with a height of 1 around the origin.
    pictures_.clear();
    const auto addPicture = [&](Rect region) {
        const float width = region.height > 0.0f ? region.width / region.height : 1.0f;
        pictures_.push_back(makeSprite({}, {-width * 0.5f, -0.5f, width, 1.0f}, region, *texture, Color::white()));
    };
    if (!texture) {
        pictures_.push_back({.xAxis = {1, 0}, .yAxis = {0, 1}, .position = {-0.5f, -0.5f}});
    } else if (regions_.empty()) {
        addPicture({0, 0, static_cast<float>(texture->size().width), static_cast<float>(texture->size().height)});
    } else {
        std::ranges::for_each(regions_, addPicture);
    }
    // The speed falls by a factor in each second, so the way is the integral of an exponential function.
    const float loss = -std::log(1.0f - drag_);
    const bool local = space_ == ParticleSpace::Local;
    constexpr float limit = std::numeric_limits<float>::max();
    Vec2 low{limit, limit};
    Vec2 high{-limit, -limit};
    sprites.reserve(particles_.size());
    for (const Particle& particle : particles_) {
        const auto age = static_cast<float>(time_ - particle.birth);
        const float life = std::clamp(age / particle.lifetime, 0.0f, 1.0f);
        const float way = loss > 1e-4f ? (1.0f - std::exp(-loss * age)) / loss : age;
        const float fall = loss > 1e-4f ? (age - way) / loss : age * age * 0.5f;
        Vec2 center = particle.position + particle.velocity * way;
        if (local) {
            center = matrix.transformPoint(center);
        }
        center = center + gravity_ * fall;
        const float size = particle.size * (sizeOverLife_.x + (sizeOverLife_.y - sizeOverLife_.x) * life);
        const float degrees = particle.rotation + particle.spin * age;
        Vec2 right{size, 0.0f};
        if (degrees != 0.0f) {
            const float angle = toRadians(degrees);
            right = {std::cos(angle) * size, std::sin(angle) * size};
        }
        Affine2 place{right, {-right.y, right.x}, center};
        if (local) {
            place.xAxis = matrix.transformVector(place.xAxis);
            place.yAxis = matrix.transformVector(place.yAxis);
        }
        const SpriteInstance& picture = pictures_[particle.choice % pictures_.size()];
        SpriteInstance sprite = picture;
        sprite.xAxis = place.transformVector(picture.xAxis);
        sprite.yAxis = place.transformVector(picture.yAxis);
        sprite.position = place.transformPoint(picture.position);
        if (colors_.size() == 1) {
            sprite.tint = colors_.front().toRgba8();
        } else {
            const float at = life * static_cast<float>(colors_.size() - 1);
            const auto index = std::min(static_cast<std::size_t>(at), colors_.size() - 2);
            const float part = at - static_cast<float>(index);
            const Color& a = colors_[index];
            const Color& b = colors_[index + 1];
            const auto mix = [&](float from, float to) { return from + (to - from) * part; };
            sprite.tint = Color{mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a)}.toRgba8();
        }
        // Around the centre in any turn.
        const float reach = std::abs(sprite.xAxis.x) + std::abs(sprite.xAxis.y) + std::abs(sprite.yAxis.x) +
                            std::abs(sprite.yAxis.y);
        low = {std::min(low.x, center.x - reach), std::min(low.y, center.y - reach)};
        high = {std::max(high.x, center.x + reach), std::max(high.y, center.y + reach)};
        sprites.push_back(sprite);
    }
    return {low.x, low.y, high.x - low.x, high.y - low.y};
}

}  // namespace mutt::dalmatian
