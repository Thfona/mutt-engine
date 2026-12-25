#pragma once

#include <memory>

#include "mutt/labrador/asset_manager.h"

namespace mutt::basset {

class MixerLibrary;

enum class LoadMode { Auto, Decoded, Streamed };

struct AudioClipSettings {
    LoadMode mode = LoadMode::Auto;
    float loopStart = 0.0f;
};

// A sound. See docs/specs/basset.md §1.
class AudioClip {
public:
    static constexpr const char* assetTypeName = "AudioClip";
    struct Decoded {
        std::shared_ptr<void> audio;  // the MIX_Audio of SDL_mixer, which stays out of public headers
        std::int64_t frames = 0;
        std::int64_t loopStart = 0;  // the frame
        int frequency = 0;
        bool streamed = false;
        std::size_t memory = 0;
    };

    AudioClip(Decoded data, std::shared_ptr<MixerLibrary> library)
        : library_(std::move(library)), data_(std::move(data)) {}

    void* audio() const { return data_.audio.get(); }
    // Frames per second. A frame has one sample for each channel.
    int frequency() const { return data_.frequency; }
    std::int64_t frames() const { return data_.frames; }
    std::int64_t loopStart() const { return data_.loopStart; }
    double duration() const { return static_cast<double>(data_.frames) / data_.frequency; }
    // Unpacked while it plays, not when it is loaded.
    bool streamed() const { return data_.streamed; }
    // Bytes of sound that are held for as long as the clip is loaded.
    std::size_t memory() const { return data_.memory; }
    labrador::AssetMemory memoryUse() const { return {.main = data_.memory}; }

private:
    std::shared_ptr<MixerLibrary> library_;  // outlives the audio
    Decoded data_;
};

// Reads WAV and Ogg Vorbis files.
class AudioClipLoader final : public labrador::AssetLoader<AudioClip> {
public:
    AudioClipLoader(std::shared_ptr<MixerLibrary> library, const collie::TypeRegistry& registry)
        : library_(std::move(library)), registry_(registry) {}
    Result<AudioClip::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    Result<std::unique_ptr<AudioClip>> finalize(AudioClip::Decoded decoded, labrador::LoadContext& context) override;

private:
    std::shared_ptr<MixerLibrary> library_;
    const collie::TypeRegistry& registry_;
};

}  // namespace mutt::basset
