#include "mutt/basset/audio_clip.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include "mixer.h"
#include "mutt/collie/serialize.h"

namespace mutt::basset {
namespace {

constexpr double streamedAbove = 10.0;  // seconds, for LoadMode::Auto

// Programs for composers can write loops into the comments of an Ogg file. The reader of SDL_mixer always obeys them, so
// that such a sound would never end. Only the import settings decide here, so the names of the comments are changed.
void hideLoopComments(std::span<std::byte> bytes) {
    constexpr std::string_view header("\x03vorbis", 7);
    constexpr std::string_view names[] = {"START=", "LENGTH=", "END=", "COUNT="};
    const std::span text(reinterpret_cast<char*>(bytes.data()), bytes.size());
    const std::string_view all(text.data(), text.size());
    const std::size_t begin = all.find(header);
    if (begin == std::string_view::npos) {
        return;
    }
    // The next packet of the file follows the comments.
    const std::size_t end = std::min(all.find("\x05vorbis", begin), all.size());
    const auto matches = [&](std::size_t at, std::string_view word) {
        return at + word.size() <= end && std::ranges::equal(all.substr(at, word.size()), word, {}, [](char c) {
                   return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
               });
    };
    for (std::size_t at = begin; at + 4 < end; ++at) {
        if (!matches(at, "LOOP")) {
            continue;
        }
        const std::size_t name = at + 4 + (all[at + 4] == '-' || all[at + 4] == '_' ? 1 : 0);
        if (std::ranges::any_of(names, [&](std::string_view word) { return matches(name, word); })) {
            text[at] = 'X';
        }
    }
}

Result<std::shared_ptr<MIX_Audio>> read(std::span<const std::byte> bytes, bool decode) {
    SDL_IOStream* stream = SDL_IOFromConstMem(bytes.data(), bytes.size());
    if (!stream) {
        return mixerError(ErrorCode::InvalidData, "the file could not be read");
    }
    const SDL_PropertiesID options = SDL_CreateProperties();
    SDL_SetPointerProperty(options, MIX_PROP_AUDIO_LOAD_IOSTREAM_POINTER, stream);
    SDL_SetBooleanProperty(options, MIX_PROP_AUDIO_LOAD_CLOSEIO_BOOLEAN, true);
    SDL_SetBooleanProperty(options, MIX_PROP_AUDIO_LOAD_PREDECODE_BOOLEAN, decode);
    SDL_SetBooleanProperty(options, MIX_PROP_AUDIO_LOAD_SKIP_METADATA_TAGS_BOOLEAN, true);
    SDL_SetBooleanProperty(options, MIX_PROP_AUDIO_LOAD_IGNORE_LOOPS_BOOLEAN, true);
    MIX_Audio* audio = MIX_LoadAudioWithProperties(options);
    SDL_DestroyProperties(options);
    if (!audio) {
        return mixerError(ErrorCode::InvalidData, "not a sound in a supported format, which are WAV and Ogg Vorbis");
    }
    return std::shared_ptr<MIX_Audio>(audio, MIX_DestroyAudio);
}

}  // namespace

Result<AudioClip::Decoded> AudioClipLoader::decode(std::span<const std::byte> bytes, const collie::Value& value) {
    MUTT_TRY_ASSIGN(const auto settings, collie::readStruct<AudioClipSettings>(registry_, value, "audio settings"));
    if (bytes.empty()) {
        return Error(ErrorCode::InvalidData, "the file is empty");
    }
    std::vector<std::byte> copy(bytes.begin(), bytes.end());
    hideLoopComments(copy);

    AudioClip::Decoded clip;
    MUTT_TRY_ASSIGN(std::shared_ptr<MIX_Audio> audio, read(copy, settings.mode == LoadMode::Decoded));
    SDL_AudioSpec format{};
    clip.frames = MIX_GetAudioDuration(audio.get());
    if (clip.frames <= 0 || !MIX_GetAudioFormat(audio.get(), &format) || format.freq <= 0) {
        return Error(ErrorCode::InvalidData, "the file contains no sound");
    }
    clip.frequency = format.freq;
    const double duration = static_cast<double>(clip.frames) / clip.frequency;
    clip.streamed = settings.mode == LoadMode::Streamed || (settings.mode == LoadMode::Auto && duration > streamedAbove);
    if (settings.mode == LoadMode::Auto && !clip.streamed) {
        MUTT_TRY_ASSIGN(audio, read(copy, true));
        clip.frames = MIX_GetAudioDuration(audio.get());
    }
    clip.memory = clip.streamed ? bytes.size()
                                : static_cast<std::size_t>(clip.frames) * static_cast<std::size_t>(SDL_AUDIO_FRAMESIZE(format));

    const double loopStart = static_cast<double>(settings.loopStart);
    if (!(loopStart >= 0.0 && loopStart < duration)) {
        return Error(ErrorCode::InvalidData, "loopStart must be a time within the sound");
    }
    clip.loopStart = std::min<std::int64_t>(std::llround(loopStart * clip.frequency), clip.frames - 1);
    clip.audio = std::move(audio);
    return clip;
}

Result<std::unique_ptr<AudioClip>> AudioClipLoader::finalize(AudioClip::Decoded decoded, labrador::LoadContext&) {
    return std::make_unique<AudioClip>(std::move(decoded), library_);
}

}  // namespace mutt::basset
