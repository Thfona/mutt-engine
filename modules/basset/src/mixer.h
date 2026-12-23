#pragma once

#include <SDL3_mixer/SDL_mixer.h>

#include <string_view>

#include "mutt/basenji/result.h"

namespace mutt::basset {

// Keeps SDL_mixer ready to use. Everything that belongs to it must be freed first.
class MixerLibrary {
public:
    MixerLibrary();
    ~MixerLibrary();
    MixerLibrary(const MixerLibrary&) = delete;
    MixerLibrary& operator=(const MixerLibrary&) = delete;
};

// An error of SDL_mixer, with its reason.
Error mixerError(ErrorCode code, std::string_view what);

// While it exists, the audio thread waits, so that several changes are heard at once.
class MixerLock {
public:
    explicit MixerLock(MIX_Mixer* mixer) : mixer_(mixer) { MIX_LockMixer(mixer_); }
    ~MixerLock() { MIX_UnlockMixer(mixer_); }
    MixerLock(const MixerLock&) = delete;
    MixerLock& operator=(const MixerLock&) = delete;

private:
    MIX_Mixer* mixer_;
};

}  // namespace mutt::basset
