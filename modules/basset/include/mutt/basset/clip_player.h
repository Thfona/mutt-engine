#pragma once

#include <memory>

#include "mutt/basset/audio_clip.h"
#include "mutt/basset/audio_service.h"

namespace mutt::basset {

// Plays one sound outside of any world, so that the editor can let the user hear a file.
class ClipPlayer {
public:
    explicit ClipPlayer(AudioOutput output);
    ~ClipPlayer();
    ClipPlayer(const ClipPlayer&) = delete;
    ClipPlayer& operator=(const ClipPlayer&) = delete;

    // From this time, in seconds. Opens the device when it is called first. Takes the place of the sound before.
    Result<void> play(labrador::AssetRef<AudioClip> clip, double from = 0.0);
    void stop();
    bool isPlaying() const;
    // Of the sound that is playing, in seconds.
    double time() const;
    // Lets time pass if there is no device. Called in every frame.
    void update(double seconds);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mutt::basset
