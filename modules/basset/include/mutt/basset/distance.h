#pragma once

#include <optional>

#include "mutt/basenji/math.h"
#include "mutt/basenji/result.h"

namespace mutt::basset {

enum class Falloff { Linear, Smooth };

// How the place of a sound changes it.
struct DistanceSettings {
    float minDistance = 2.0f;   // world units. Full volume up to here
    float maxDistance = 20.0f;  // silent from here on
    Falloff falloff = Falloff::Linear;
    float panStrength = 1.0f;  // 0 keeps the sound in the middle
};
Result<void> checkDistance(float distance);
Result<void> checkPanStrength(float strength);

// Where someone hears from. The rotation is that of the camera, in degrees.
struct Ear {
    Vec2 position;
    float rotation = 0.0f;
};

// The volume of both sides. Both are 1 for a sound in the middle that is close.
struct Sides {
    float left = 1.0f;
    float right = 1.0f;
    friend bool operator==(const Sides&, const Sides&) = default;
};

// From 0 to 1, without the side.
float volumeAt(float distance, const DistanceSettings& settings);
Sides sidesOf(Vec2 sound, const Ear& ear, const DistanceSettings& settings);

}  // namespace mutt::basset
