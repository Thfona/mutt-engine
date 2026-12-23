#pragma once

#include <functional>
#include <map>
#include <string>

#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"

namespace mutt::basset {

struct AudioGroup {
    float volume = 1.0f;
    bool playsWhilePaused = false;
};

// The "audio" section of the project file. See docs/specs/basset.md §3.
struct AudioSettings {
    int voices = 64;
    bool muteWhenUnfocused = false;
    std::map<std::string, AudioGroup, std::less<>> groups{
        {"music", {0.8f, true}}, {"effects", {1.0f, false}}, {"ui", {1.0f, true}}};
};

Result<AudioSettings> readAudioSettings(const collie::Value& section);

}  // namespace mutt::basset
