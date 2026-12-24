#include "mutt/basset/distance.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mutt::basset {

Result<void> checkDistance(float distance) {
    if (!(distance >= 0.0f) || !std::isfinite(distance)) {
        return Error(ErrorCode::InvalidArgument, "a distance cannot be less than 0");
    }
    return {};
}

Result<void> checkPanStrength(float strength) {
    if (!(strength >= 0.0f && strength <= 1.0f)) {
        return Error(ErrorCode::InvalidArgument, "panStrength must be from 0 to 1");
    }
    return {};
}

float volumeAt(float distance, const DistanceSettings& settings) {
    if (distance >= settings.maxDistance) {
        return 0.0f;
    }
    if (distance <= settings.minDistance) {
        return 1.0f;
    }
    const float left = (settings.maxDistance - distance) / (settings.maxDistance - settings.minDistance);
    return settings.falloff == Falloff::Smooth ? left * left : left;
}

Sides sidesOf(Vec2 sound, const Ear& ear, const DistanceSettings& settings) {
    const Vec2 way = sound - ear.position;
    const float volume = volumeAt(length(way), settings);
    if (volume <= 0.0f) {
        return {0.0f, 0.0f};
    }
    const float turned = toRadians(ear.rotation);
    const float right = way.x * std::cos(turned) + way.y * std::sin(turned);
    const float side = std::clamp(right / settings.maxDistance, -1.0f, 1.0f) * settings.panStrength;
    // The squares of both add up to 2 everywhere, which is what a sound in the middle has.
    const float angle = (side + 1.0f) * std::numbers::pi_v<float> / 4.0f;
    const float loudness = volume * std::numbers::sqrt2_v<float>;
    return {loudness * std::cos(angle), loudness * std::sin(angle)};
}

}  // namespace mutt::basset
