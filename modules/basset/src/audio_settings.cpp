#include "mutt/basset/audio_settings.h"

#include <format>

#include "mutt/beagle/log.h"

namespace mutt::basset {
namespace {

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, "audio: " + std::move(text)); }

Result<void> readGroup(const std::string& name, const collie::Value& value, AudioSettings& settings) {
    const collie::Object* object = value.asObject();
    if (name.empty() || name == "master") {
        return invalid(std::format("a group cannot be called \"{}\"", name));
    }
    if (!object) {
        return invalid(std::format("group \"{}\": expected an object, but got {}", name, value.typeName()));
    }
    AudioGroup& group = settings.groups[name];
    for (const auto& [key, entry] : *object) {
        if (key == "volume" && entry.isNumber() && entry.number() >= 0.0 && entry.number() <= 1.0) {
            group.volume = static_cast<float>(entry.number());
        } else if (key == "playsWhilePaused" && entry.asBool()) {
            group.playsWhilePaused = *entry.asBool();
        } else if (key == "volume" || key == "playsWhilePaused") {
            return invalid(std::format("group \"{}\": invalid value of \"{}\"", name, key));
        } else {
            MUTT_LOG_WARN("basset", "audio: group \"{}\": unknown entry \"{}\" is ignored", name, key);
        }
    }
    return {};
}

}  // namespace

Result<AudioSettings> readAudioSettings(const collie::Value& section) {
    AudioSettings settings;
    const collie::Object* object = section.asObject();
    if (!object) {
        return invalid(std::format("expected an object, but got {}", section.typeName()));
    }
    for (const auto& [key, value] : *object) {
        if (key == "voices") {
            if (!value.isNumber() || !(value.number() >= 1.0 && value.number() <= 256.0)) {
                return invalid("voices must be a number from 1 to 256");
            }
            settings.voices = static_cast<int>(value.number());
        } else if (key == "muteWhenUnfocused" && value.asBool()) {
            settings.muteWhenUnfocused = *value.asBool();
        } else if (key == "groups" && value.asObject()) {
            for (const auto& [name, group] : *value.asObject()) {
                MUTT_TRY(readGroup(name, group, settings));
            }
        } else if (key == "muteWhenUnfocused" || key == "groups") {
            return invalid(std::format("invalid value of \"{}\"", key));
        } else {
            MUTT_LOG_WARN("basset", "audio: unknown entry \"{}\" is ignored", key);
        }
    }
    return settings;
}

}  // namespace mutt::basset
