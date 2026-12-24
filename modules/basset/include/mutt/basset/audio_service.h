#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "mutt/basset/audio_clip.h"
#include "mutt/basset/audio_settings.h"
#include "mutt/basset/distance.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/component.h"
#include "mutt/labrador/asset.h"
#include "mutt/newfoundland/platform.h"

namespace mutt::corgi {
struct FrameTime;
}

namespace mutt::basset {

class AudioSource;

struct FadeOptions {
    std::optional<float> fade{};  // seconds
};
struct PlayOnceOptions {
    float volume = 1.0f;
    float pitch = 1.0f;
    std::string group = "effects";
    int priority = 0;
    std::optional<Vec2> position{};  // in the world. Without one, the rest is not used
    float minDistance = DistanceSettings().minDistance;
    float maxDistance = DistanceSettings().maxDistance;
    Falloff falloff = Falloff::Linear;
    float panStrength = 1.0f;
};
struct MusicOptions {
    std::optional<float> fade{};  // 1 to replace other music, and otherwise 0
    bool loop = true;
};

// Sent to the object of a source when its sound ends by itself.
struct SoundFinished {
    Handle<corgi::Component> source;
    labrador::AssetRef<AudioClip> clip;
};

enum class AudioOutput {
    Device,  // the speakers. Without any, a warning is logged and the game is silent
    None,    // sounds advance with the time of the frames
};

// A sound that is playing, or was. Never refers to a later sound that uses the same voice.
struct VoiceId {
    std::uint32_t index = 0;
    std::uint32_t serial = 0;  // 0 means none
};

// The Audio service. It plays the sounds of one world. See docs/specs/basset.md.
class AudioService final : public collie::Reflected {
public:
    AudioService(corgi::World& world, std::shared_ptr<MixerLibrary> library, AudioSettings settings, AudioOutput output);
    ~AudioService() override;

    // --- Lua ---

    Result<void> playOnce(const labrador::AssetRef<AudioClip>& clip, const std::optional<PlayOnceOptions>& options);
    Result<void> playMusic(const labrador::AssetRef<AudioClip>& clip, const std::optional<MusicOptions>& options);
    Result<void> stopMusic(const std::optional<FadeOptions>& options);
    Result<float> volume(const std::string& group) const;
    Result<void> setVolume(const std::string& group, float volume);

    bool hasGroup(std::string_view name) const;
    // Who hears without an AudioListener: the camera. Basset does not know about cameras, so the engine tells it. The
    // turn of the camera counts for a listener as well.
    void setCamera(std::function<std::optional<Ear>()> camera);
    // Numbers for listeners, in the order in which they are enabled.
    std::uint64_t nextListener();
    // What the last frame sounded like: left and right samples in turn, 48,000 of each per second. Only without a device.
    std::span<const float> mixed() const;

    // --- For AudioSource ---

    // Takes the volume and the other values from the source, now and in every frame. Nothing plays if every voice is
    // busy with something more important.
    Result<VoiceId> play(const AudioSource& source, float fade);
    void stop(VoiceId voice, float fade);
    void setPaused(VoiceId voice, bool paused);
    // Neither stopped, paused, nor finished. A pause of the game does not count.
    bool isPlaying(VoiceId voice) const;
    double time(VoiceId voice) const;
    void setTime(VoiceId voice, double seconds);

    // --- For the systems of BassetModule ---

    // Sends the events of sounds that have ended.
    void beginFrame(std::span<const newfoundland::PlatformEvent> events);
    void endFrame(const corgi::FrameTime& time);
    void setSuspended(bool suspended);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mutt::basset
