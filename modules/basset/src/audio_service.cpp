#include "mutt/basset/audio_service.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "mixer.h"
#include "mutt/basset/audio_listener.h"
#include "mutt/basset/audio_source.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::basset {
namespace {

using ClipRef = labrador::AssetRef<AudioClip>;

constexpr int silentFrequency = 48000;
constexpr std::string_view master = "master";

Error invalid(std::string text) { return Error(ErrorCode::InvalidArgument, std::move(text)); }
Error unknownGroup(std::string_view name) { return invalid(std::format("there is no audio group \"{}\"", name)); }

Result<void> checkClip(const ClipRef& clip) {
    if (!clip.slot()) {
        return invalid("there is no sound to play");
    }
    return {};
}

Result<void> checkFade(float seconds) {
    if (!(seconds >= 0.0f) || !std::isfinite(seconds)) {
        return invalid("a fade cannot take less than 0 seconds");
    }
    return {};
}

}  // namespace

struct AudioService::Impl {
    // How a sound should be heard. Follows the source, if it has one.
    struct Sound {
        ClipRef clip;
        std::string group{};
        float volume = 1.0f;
        float pitch = 1.0f;
        bool loop = false;
        int priority = 0;
        Handle<corgi::Component> source{};
        std::optional<Vec2> position{};  // of a positional sound
        DistanceSettings distance{};
    };
    // Makes a sound positional. Volumes change over a few milliseconds, because a jump would be heard as a click. The
    // mixer calls it, and has its lock then.
    struct Panner {
        Sides now{};
        Sides goal{};
        int remaining = 0;  // samples until the goal
        bool isNew = false;

        static constexpr int partOfSecond = 100;

        static void SDLCALL callback(void* userdata, MIX_Track*, const SDL_AudioSpec* spec, float* samples, int count) {
            static_cast<Panner*>(userdata)->process(*spec, std::span(samples, static_cast<std::size_t>(count)));
        }
        void process(const SDL_AudioSpec& spec, std::span<float> samples) {
            if (std::exchange(isNew, false)) {
                remaining = std::max(spec.freq / partOfSecond, 1);
            }
            for (std::size_t i = 0; i + 1 < samples.size(); i += 2) {
                if (remaining > 0) {
                    const float part = 1.0f / static_cast<float>(remaining--);
                    now = {std::lerp(now.left, goal.left, part), std::lerp(now.right, goal.right, part)};
                }
                // Each sound comes from one point, also if its file has two sides.
                const float middle = (samples[i] + samples[i + 1]) * 0.5f;
                samples[i] = middle * now.left;
                samples[i + 1] = middle * now.right;
            }
        }
    };
    struct Voice {
        MIX_Track* track = nullptr;
        std::uint32_t serial = 0;
        bool busy = false;
        bool stopping = false;  // fades out
        bool paused = false;    // by a script
        Sound sound{};
        // What the track was told last.
        float gain = -1.0f;
        float pitch = 1.0f;
        bool loops = false;
        bool halted = false;
        bool positional = false;
        Panner panner{};
    };

    corgi::World& world;
    std::shared_ptr<MixerLibrary> library;
    AudioSettings settings;
    float masterVolume = 1.0f;
    bool unfocused = false;
    MIX_Mixer* mixer = nullptr;
    bool device = false;
    SDL_PropertiesID options = 0;  // for starting a track, used again each time
    // Those for music come after the others.
    std::vector<Voice> voices{};
    std::vector<SoundFinished> finished{};
    std::vector<float> mixed{};
    double framesDue = 0.0;
    std::function<std::optional<Ear>()> camera{};
    std::uint64_t listeners = 0;  // enabled so far

    std::size_t firstMusic() const { return voices.size() - 2; }

    Voice* find(VoiceId id) {
        if (id.serial == 0 || id.index >= voices.size()) {
            return nullptr;
        }
        Voice& voice = voices[id.index];
        return voice.busy && voice.serial == id.serial ? &voice : nullptr;
    }

    static bool hasEnded(const Voice& voice) {
        return !MIX_TrackPlaying(voice.track) && !MIX_TrackPaused(voice.track);
    }

    void free(Voice& voice) {
        MIX_SetTrackAudio(voice.track, nullptr);  // which would keep it in memory
        voice.busy = false;
        voice.sound = {};
    }

    void stopNow(Voice& voice) {
        MIX_StopTrack(voice.track, 0);
        free(voice);
    }

    // Finds the sounds that have ended by themselves.
    void collectEnded() {
        for (Voice& voice : voices) {
            if (voice.busy && hasEnded(voice)) {
                if (!voice.stopping && voice.sound.source) {
                    finished.push_back({voice.sound.source, voice.sound.clip});
                }
                free(voice);
            }
        }
    }

    float gainOf(const Sound& sound) const {
        const auto group = settings.groups.find(sound.group);
        return sound.volume * (group == settings.groups.end() ? 1.0f : group->second.volume);
    }

    // Whether a pause of the game stops it.
    bool isHeld(const Sound& sound, bool gamePaused) const {
        return isHeld(sound.group, world.find(sound.source), gamePaused);
    }
    bool isHeld(const std::string& name, const corgi::Component* source, bool gamePaused) const {
        if (!gamePaused) {
            return false;
        }
        const auto group = settings.groups.find(name);
        return !(group != settings.groups.end() && group->second.playsWhilePaused) &&
               !(source && source->gameObject().runsWhilePaused());
    }

    static Vec2 drawnPosition(const corgi::Component& component, float alpha) {
        return component.transform().renderMatrix(alpha).translation;
    }

    // Without a camera and a listener, positional sounds are heard like the others.
    std::optional<Ear> ear() const {
        std::optional<Ear> ear = camera ? camera() : std::nullopt;
        const AudioListener* used = nullptr;
        world.each<AudioListener>([&](const AudioListener& listener) {
            if (!used || listener.enabledAs() > used->enabledAs()) {
                used = &listener;
            }
        });
        if (used) {
            ear = Ear{drawnPosition(*used, world.frameTime().alpha), ear ? ear->rotation : 0.0f};
        }
        return ear;
    }

    void follow(Sound& sound, const AudioSource& source) const {
        sound.group = source.group();
        sound.volume = source.volume();
        sound.pitch = source.pitch();
        sound.loop = source.loop();
        sound.priority = source.priority();
        sound.position = source.positional() ? std::optional(drawnPosition(source, world.frameTime().alpha)) : std::nullopt;
        sound.distance = source.distance();
    }

    // Tells the mixer how loud each side is.
    static void place(Voice& voice, const std::optional<Ear>& ear) {
        const Sound& sound = voice.sound;
        const bool positional = sound.position && ear;
        if (positional) {
            const Sides sides = sidesOf(*sound.position, *ear, sound.distance);
            if (!voice.positional) {
                voice.panner = {.now = sides, .goal = sides};
            } else if (sides != voice.panner.goal) {
                voice.panner.goal = sides;
                voice.panner.isNew = true;
            }
        }
        if (positional != voice.positional) {
            voice.positional = positional;
            constexpr MIX_StereoGains both{1.0f, 1.0f};
            MIX_SetTrackStereo(voice.track, positional ? &both : nullptr);
            MIX_SetTrackCookedCallback(voice.track, positional ? &Panner::callback : nullptr, &voice.panner);
        }
    }

    // Tells the track what has changed.
    void apply(Voice& voice, bool gamePaused) {
        const Sound& sound = voice.sound;
        if (const float gain = gainOf(sound); gain != voice.gain) {
            voice.gain = gain;
            MIX_SetTrackGain(voice.track, gain);
        }
        if (sound.pitch != voice.pitch) {
            voice.pitch = sound.pitch;
            MIX_SetTrackFrequencyRatio(voice.track, sound.pitch);
        }
        if (sound.loop != voice.loops && !voice.stopping) {
            voice.loops = sound.loop;
            MIX_SetTrackLoops(voice.track, sound.loop ? -1 : 0);
        }
        if (const bool halt = voice.paused || isHeld(sound, gamePaused); halt != voice.halted) {
            voice.halted = halt;
            if (halt) {
                MIX_PauseTrack(voice.track);
            } else {
                MIX_ResumeTrack(voice.track);
            }
        }
    }

    // Fades are counted in frames of the sound, which pass faster with a higher pitch.
    static std::int64_t fadeFrames(const Sound& sound, float seconds) {
        return std::llround(static_cast<double>(seconds) * sound.clip->frequency() * static_cast<double>(sound.pitch));
    }

    void stop(Voice& voice, float fade) {
        const std::int64_t frames = fadeFrames(voice.sound, fade);
        if (frames <= 0 || voice.paused) {
            stopNow(voice);
        } else if (!voice.stopping) {
            voice.stopping = true;
            MIX_StopTrack(voice.track, frames);
        }
    }

    static bool isInReach(const Sound& sound, const std::optional<Ear>& ear) {
        return !sound.position || !ear || volumeAt(distance(*sound.position, ear->position), sound.distance) > 0.0f;
    }
    float loudness(const Sound& sound, const std::optional<Ear>& ear) const {
        return gainOf(sound) *
               (sound.position && ear ? volumeAt(distance(*sound.position, ear->position), sound.distance) : 1.0f);
    }

    // nullptr if every voice is busy with something more important.
    Voice* chooseVoice(const Sound& sound, const std::optional<Ear>& ear) {
        const std::span general(voices.data(), firstMusic());
        const auto isFree = [](const Voice& voice) { return !voice.busy; };
        auto found = std::ranges::find_if(general, isFree);
        if (found == general.end()) {
            collectEnded();
            found = std::ranges::find_if(general, isFree);
        }
        if (found == general.end()) {
            found = std::ranges::min_element(general, {}, [&](const Voice& voice) {
                return std::tuple(isInReach(voice.sound, ear), voice.sound.priority, loudness(voice.sound, ear));
            });
            if (std::pair(isInReach(found->sound, ear), found->sound.priority) >
                std::pair(isInReach(sound, ear), sound.priority)) {
                return nullptr;
            }
        }
        return &*found;
    }

    Result<void> start(Voice& voice, Sound sound, float fade, const std::optional<Ear>& ear = {}) {
        const AudioClip* clip = sound.clip.get();
        const MixerLock lock(mixer);
        if (voice.busy) {
            stopNow(voice);
        }
        if (!MIX_SetTrackAudio(voice.track, static_cast<MIX_Audio*>(clip->audio()))) {
            return mixerError(ErrorCode::InvalidData, "the sound cannot be played");
        }
        SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, sound.loop ? -1 : 0);
        SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOP_START_FRAME_NUMBER, clip->loopStart());
        SDL_SetNumberProperty(options, MIX_PROP_PLAY_FADE_IN_FRAMES_NUMBER, fadeFrames(sound, fade));
        if (!MIX_PlayTrack(voice.track, options)) {
            return mixerError(ErrorCode::InvalidData, "the sound cannot be played");
        }
        ++voice.serial;
        voice.busy = true;
        voice.stopping = false;
        voice.paused = false;
        voice.halted = false;
        voice.loops = sound.loop;
        voice.sound = std::move(sound);
        apply(voice, world.frameTime().paused);
        place(voice, ear);
        voice.panner.now = voice.panner.goal;  // the voice may have been elsewhere before
        voice.panner.remaining = 0;
        voice.panner.isNew = false;
        return {};
    }

    void applyMaster() {
        MIX_SetMixerGain(mixer, unfocused && settings.muteWhenUnfocused ? 0.0f : masterVolume);
    }

    // Lets time pass for a mixer without a device.
    void generate(float seconds) {
        framesDue += static_cast<double>(seconds) * silentFrequency;
        const auto frames = static_cast<std::size_t>(framesDue);
        framesDue -= static_cast<double>(frames);
        mixed.resize(frames * 2);
        if (!mixed.empty()) {
            MIX_Generate(mixer, mixed.data(), static_cast<int>(mixed.size() * sizeof(float)));
        }
    }
};

AudioService::AudioService(corgi::World& world, std::shared_ptr<MixerLibrary> library, AudioSettings settings,
                           AudioOutput output)
    : impl_(std::make_unique<Impl>(Impl{.world = world, .library = std::move(library), .settings = std::move(settings)})) {
    if (world.isEditMode()) {
        return;
    }
    if (output == AudioOutput::Device) {
        impl_->mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
        impl_->device = impl_->mixer != nullptr;
        if (!impl_->mixer) {
            MUTT_LOG_WARN("basset", "{}", mixerError(ErrorCode::Unavailable, "the game is silent").text());
        }
    }
    if (!impl_->mixer) {
        const SDL_AudioSpec format{SDL_AUDIO_F32, 2, silentFrequency};
        impl_->mixer = MIX_CreateMixer(&format);
    }
    if (!impl_->mixer) {
        MUTT_LOG_ERROR("basset", "{}", mixerError(ErrorCode::Unavailable, "no sounds can be played").text());
        return;
    }
    impl_->options = SDL_CreateProperties();
    impl_->voices.resize(static_cast<std::size_t>(impl_->settings.voices) + 2);
    for (Impl::Voice& voice : impl_->voices) {
        voice.track = MIX_CreateTrack(impl_->mixer);
    }
}

AudioService::~AudioService() {
    if (impl_->mixer) {
        MIX_DestroyMixer(impl_->mixer);  // with its tracks
        SDL_DestroyProperties(impl_->options);
    }
}

void AudioService::setCamera(std::function<std::optional<Ear>()> camera) { impl_->camera = std::move(camera); }

std::uint64_t AudioService::nextListener() { return ++impl_->listeners; }

bool AudioService::hasGroup(std::string_view name) const { return impl_->settings.groups.contains(name); }

std::span<const float> AudioService::mixed() const { return impl_->mixed; }

Result<void> AudioService::playOnce(const ClipRef& clip, const std::optional<PlayOnceOptions>& given) {
    MUTT_TRY(checkClip(clip));
    const PlayOnceOptions options = given ? *given : PlayOnceOptions();
    if (!(options.volume >= 0.0f && options.volume <= 1.0f)) {
        return invalid("a volume must be from 0 to 1");
    }
    if (!(options.pitch >= 0.25f && options.pitch <= 4.0f)) {
        return invalid("a pitch must be from 0.25 to 4");
    }
    if (!hasGroup(options.group)) {
        return unknownGroup(options.group);
    }
    if (options.position) {
        if (!std::isfinite(options.position->x) || !std::isfinite(options.position->y)) {
            return invalid("a position must be finite");
        }
        MUTT_TRY(checkDistance(options.minDistance));
        MUTT_TRY(checkDistance(options.maxDistance));
        MUTT_TRY(checkPanStrength(options.panStrength));
    }
    if (!impl_->mixer || !clip) {
        return {};  // a problem with the file was already logged
    }
    Impl::Sound sound{.clip = clip, .group = options.group, .volume = options.volume, .pitch = options.pitch,
                      .loop = false, .priority = options.priority, .position = options.position,
                      .distance = {options.minDistance, options.maxDistance, options.falloff, options.panStrength}};
    const std::optional<Ear> ear = impl_->ear();
    if (Impl::Voice* voice = impl_->chooseVoice(sound, ear)) {
        return impl_->start(*voice, std::move(sound), 0.0f, ear);
    }
    return {};
}

Result<void> AudioService::playMusic(const ClipRef& clip, const std::optional<MusicOptions>& given) {
    MUTT_TRY(checkClip(clip));
    const MusicOptions options = given ? *given : MusicOptions();
    MUTT_TRY(checkFade(options.fade.value_or(0.0f)));
    if (!impl_->mixer || !clip) {
        return {};
    }
    impl_->collectEnded();
    const std::span music = std::span(impl_->voices).subspan(impl_->firstMusic());
    const auto isCurrent = [](const Impl::Voice& voice) { return voice.busy && !voice.stopping; };
    const auto current = std::ranges::find_if(music, isCurrent);
    if (current != music.end() && current->sound.clip == clip) {
        return {};
    }
    // The other one is free, or fades out already.
    Impl::Voice& next = current == music.begin() ? music[1] : music[0];
    // Without other music, the beginning of the track is heard in full.
    const float fade = options.fade.value_or(std::ranges::any_of(music, &Impl::Voice::busy) ? 1.0f : 0.0f);
    const MixerLock lock(impl_->mixer);
    if (current != music.end()) {
        impl_->stop(*current, fade);
    }
    return impl_->start(next, {.clip = clip, .group = "music", .loop = options.loop}, fade);
}

Result<void> AudioService::stopMusic(const std::optional<FadeOptions>& options) {
    const float fade = options ? options->fade.value_or(1.0f) : 1.0f;
    MUTT_TRY(checkFade(fade));
    if (impl_->mixer) {
        for (Impl::Voice& voice : std::span(impl_->voices).subspan(impl_->firstMusic())) {
            if (voice.busy) {
                impl_->stop(voice, fade);
            }
        }
    }
    return {};
}

Result<float> AudioService::volume(const std::string& group) const {
    if (group == master) {
        return impl_->masterVolume;
    }
    const auto found = impl_->settings.groups.find(group);
    if (found == impl_->settings.groups.end()) {
        return unknownGroup(group);
    }
    return found->second.volume;
}

Result<void> AudioService::setVolume(const std::string& group, float volume) {
    if (!(volume >= 0.0f && volume <= 1.0f)) {
        return invalid("a volume must be from 0 to 1");
    }
    if (group == master) {
        impl_->masterVolume = volume;
        return {};
    }
    const auto found = impl_->settings.groups.find(group);
    if (found == impl_->settings.groups.end()) {
        return unknownGroup(group);
    }
    found->second.volume = volume;
    return {};
}

Result<VoiceId> AudioService::play(const AudioSource& source, float fade) {
    MUTT_TRY(checkClip(source.clip()));
    if (!hasGroup(source.group())) {
        return unknownGroup(source.group());
    }
    if (!impl_->mixer || !source.clip()) {
        return VoiceId();
    }
    Impl::Sound sound{.clip = source.clip(), .source = source.handle()};
    impl_->follow(sound, source);
    const std::optional<Ear> ear = impl_->ear();
    Impl::Voice* voice = impl_->chooseVoice(sound, ear);
    if (!voice) {
        return VoiceId();
    }
    MUTT_TRY(impl_->start(*voice, std::move(sound), fade, ear));
    return VoiceId{static_cast<std::uint32_t>(voice - impl_->voices.data()), voice->serial};
}

void AudioService::stop(VoiceId id, float fade) {
    if (Impl::Voice* voice = impl_->find(id)) {
        impl_->stop(*voice, fade);
    }
}

void AudioService::setPaused(VoiceId id, bool paused) {
    if (Impl::Voice* voice = impl_->find(id)) {
        voice->paused = paused;
        impl_->apply(*voice, impl_->world.frameTime().paused);
    }
}

bool AudioService::isPlaying(VoiceId id) const {
    const Impl::Voice* voice = impl_->find(id);
    return voice && !voice->paused && !voice->stopping && !Impl::hasEnded(*voice);
}

double AudioService::time(VoiceId id) const {
    const Impl::Voice* voice = impl_->find(id);
    return voice ? static_cast<double>(MIX_GetTrackPlaybackPosition(voice->track)) / voice->sound.clip->frequency() : 0.0;
}

void AudioService::setTime(VoiceId id, double seconds) {
    if (const Impl::Voice* voice = impl_->find(id)) {
        const AudioClip& clip = *voice->sound.clip;
        const double time = std::clamp(seconds, 0.0, clip.duration());
        MIX_SetTrackPlaybackPosition(voice->track, std::min(std::llround(time * clip.frequency()),
                                                            static_cast<long long>(clip.frames())));
    }
}

void AudioService::beginFrame(std::span<const newfoundland::PlatformEvent> events) {
    for (const newfoundland::PlatformEvent& event : events) {
        if (const auto* focus = std::get_if<newfoundland::WindowFocusEvent>(&event)) {
            impl_->unfocused = !focus->focused;
        }
    }
    if (!impl_->mixer) {
        return;
    }
    impl_->collectEnded();
    // Scripts that receive an event can start other sounds.
    for (const SoundFinished& event : std::exchange(impl_->finished, {})) {
        if (const corgi::Component* source = impl_->world.find(event.source); source && !source->isDestroyed()) {
            source->gameObject().events().emit(event);
        }
    }
}

void AudioService::endFrame(const corgi::FrameTime& time) {
    if (!impl_->mixer) {
        return;
    }
    impl_->world.each<AudioSource>([&](AudioSource& source) {
        if (!impl_->isHeld(source.group(), &source, time.paused)) {
            source.advance(time.unscaledDelta);
        }
    });
    const std::optional<Ear> ear = impl_->ear();
    {
        const MixerLock lock(impl_->mixer);
        for (Impl::Voice& voice : impl_->voices) {
            if (!voice.busy) {
                continue;
            }
            if (const auto* source = dynamic_cast<const AudioSource*>(impl_->world.find(voice.sound.source))) {
                impl_->follow(voice.sound, *source);
            }
            impl_->apply(voice, time.paused);
            Impl::place(voice, ear);
        }
        impl_->applyMaster();
    }
    if (!impl_->device) {
        impl_->generate(time.unscaledDelta);
    }
}

void AudioService::setSuspended(bool suspended) {
    if (!impl_->device) {
        return;  // it only advances with the frames
    }
    const auto id = static_cast<SDL_AudioDeviceID>(
        SDL_GetNumberProperty(MIX_GetMixerProperties(impl_->mixer), MIX_PROP_MIXER_DEVICE_NUMBER, 0));
    if (suspended ? !SDL_PauseAudioDevice(id) : !SDL_ResumeAudioDevice(id)) {
        MUTT_LOG_WARN("basset", "the sound could not be paused or resumed: {}", SDL_GetError());
    }
}

}  // namespace mutt::basset
