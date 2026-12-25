#include "mutt/basset/clip_player.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "mixer.h"
#include "mutt/beagle/log.h"

namespace mutt::basset {
namespace {

constexpr int silentFrequency = 48000;

}  // namespace

struct ClipPlayer::Impl {
    MixerLibrary library;
    AudioOutput output = AudioOutput::Device;
    MIX_Mixer* mixer = nullptr;
    MIX_Track* track = nullptr;
    bool device = false;
    labrador::AssetRef<AudioClip> clip{};
    double framesDue = 0.0;
    std::vector<float> mixed{};

    Result<void> open() {
        if (track) {
            return {};
        }
        if (output == AudioOutput::Device) {
            mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
            if (!mixer) {
                return mixerError(ErrorCode::Unavailable, "no sound can be heard");
            }
            device = true;
        } else {
            const SDL_AudioSpec format{SDL_AUDIO_F32, 2, silentFrequency};
            mixer = MIX_CreateMixer(&format);
        }
        track = mixer ? MIX_CreateTrack(mixer) : nullptr;
        if (!track) {
            Error error = mixerError(ErrorCode::Unavailable, "no sound can be played");
            close();
            return error;
        }
        return {};
    }
    void close() {
        if (mixer) {
            MIX_DestroyMixer(mixer);  // with its track
        }
        mixer = nullptr;
        track = nullptr;
        device = false;
    }
};

ClipPlayer::ClipPlayer(AudioOutput output) : impl_(std::make_unique<Impl>()) { impl_->output = output; }

ClipPlayer::~ClipPlayer() { impl_->close(); }

Result<void> ClipPlayer::play(labrador::AssetRef<AudioClip> clip, double from) {
    if (!clip) {
        return Error(ErrorCode::InvalidArgument, "the sound could not be loaded");
    }
    MUTT_TRY(impl_->open());
    stop();
    if (!MIX_SetTrackAudio(impl_->track, static_cast<MIX_Audio*>(clip->audio())) || !MIX_PlayTrack(impl_->track, 0)) {
        return mixerError(ErrorCode::InvalidData, "the sound cannot be played");
    }
    if (from > 0.0) {
        const auto frame = static_cast<std::int64_t>(std::llround(from * clip->frequency()));
        MIX_SetTrackPlaybackPosition(impl_->track, std::min(frame, clip->frames() - 1));
    }
    impl_->clip = std::move(clip);
    return {};
}

void ClipPlayer::stop() {
    if (impl_->track) {
        MIX_StopTrack(impl_->track, 0);
        MIX_SetTrackAudio(impl_->track, nullptr);  // which would keep it in memory
    }
    impl_->clip = {};
}

bool ClipPlayer::isPlaying() const { return impl_->track && impl_->clip && MIX_TrackPlaying(impl_->track); }

double ClipPlayer::time() const {
    return isPlaying() ? static_cast<double>(MIX_GetTrackPlaybackPosition(impl_->track)) / impl_->clip->frequency() : 0.0;
}

void ClipPlayer::update(double seconds) {
    if (!impl_->clip) {
        return;
    }
    if (!isPlaying()) {
        stop();
        return;
    }
    if (impl_->device) {
        return;
    }
    // The sound itself is of no interest, and a long frame does not need a long buffer.
    impl_->framesDue += std::clamp(seconds, 0.0, 1.0) * silentFrequency;
    const auto frames = static_cast<std::size_t>(impl_->framesDue);
    impl_->framesDue -= static_cast<double>(frames);
    impl_->mixed.resize(frames * 2);
    if (!impl_->mixed.empty()) {
        MIX_Generate(impl_->mixer, impl_->mixed.data(), static_cast<int>(impl_->mixed.size() * sizeof(float)));
    }
}

}  // namespace mutt::basset
