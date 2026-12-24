#pragma once

#include <optional>
#include <string>

#include "mutt/basset/audio_service.h"
#include "mutt/corgi/component.h"

namespace mutt::basset {

// Plays one sound at a time. See docs/specs/basset.md §2.1.
class AudioSource final : public corgi::Component {
public:
    const labrador::AssetRef<AudioClip>& clip() const { return clip_; }
    // A sound that is playing goes on. The next call of play uses the new clip.
    void setClip(labrador::AssetRef<AudioClip> clip) { clip_ = std::move(clip); }
    const std::string& group() const { return group_; }
    // An unknown group is refused while a sound plays, and otherwise when one starts.
    Result<void> setGroup(std::string group);
    float volume() const { return volume_; }
    // Ends a fade.
    Result<void> setVolume(float volume);
    float pitch() const { return pitch_; }
    Result<void> setPitch(float pitch);
    bool loop() const { return loop_; }
    void setLoop(bool loop) { loop_ = loop; }
    bool playOnStart() const { return playOnStart_; }
    void setPlayOnStart(bool play) { playOnStart_ = play; }
    int priority() const { return priority_; }
    void setPriority(int priority) { priority_ = priority; }
    // Volume and side depend on the place of the object.
    bool positional() const { return positional_; }
    void setPositional(bool positional) { positional_ = positional; }
    const DistanceSettings& distance() const { return distance_; }
    float minDistance() const { return distance_.minDistance; }
    Result<void> setMinDistance(float distance);
    float maxDistance() const { return distance_.maxDistance; }
    Result<void> setMaxDistance(float distance);
    Falloff falloff() const { return distance_.falloff; }
    void setFalloff(Falloff falloff) { distance_.falloff = falloff; }
    float panStrength() const { return distance_.panStrength; }
    Result<void> setPanStrength(float strength);

    // Always from the beginning.
    Result<void> play(const std::optional<FadeOptions>& options = {});
    Result<void> stop(const std::optional<FadeOptions>& options = {});
    void pause();
    void resume();
    Result<void> fadeTo(float volume, float seconds);
    bool isPlaying() const;
    // Seconds. Without a sound, it is 0 and cannot be changed.
    double time() const;
    Result<void> setTime(double seconds);

    std::string problem() const override;

    // Moves a fade on.
    void advance(float seconds);

protected:
    corgi::Callbacks callbacks() const override {
        return corgi::Callbacks::Start | corgi::Callbacks::Disable | corgi::Callbacks::Destroy;
    }
    void OnStart() override;
    void OnDisable() override { stopNow(); }
    void OnDestroy() override { stopNow(); }

private:
    struct Fade {
        float from = 0.0f;
        float to = 0.0f;
        float seconds = 0.0f;
        float elapsed = 0.0f;
    };

    AudioService* service() const;
    void stopNow();

    labrador::AssetRef<AudioClip> clip_;
    std::string group_ = "effects";
    float volume_ = 1.0f;
    float pitch_ = 1.0f;
    bool loop_ = false;
    bool playOnStart_ = false;
    int priority_ = 0;
    bool positional_ = false;
    DistanceSettings distance_;
    std::optional<Fade> fade_;
    VoiceId voice_;
};

}  // namespace mutt::basset
