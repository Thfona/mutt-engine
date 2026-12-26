#include "mutt/basset/basset_module.h"

#include "mixer.h"
#include "mutt/basset/audio_listener.h"
#include "mutt/basset/audio_source.h"
#include "mutt/corgi/world.h"

namespace mutt::basset {
namespace {

using collie::Attr;
using corgi::Phase;

class BeginAudioFrame final : public corgi::System {
public:
    BeginAudioFrame(AudioService& audio, const newfoundland::Platform& platform) : audio_(audio), platform_(platform) {}
    Phase phase() const override { return Phase::Input; }
    void run(corgi::World&, const corgi::FrameTime&) override { audio_.beginFrame(platform_.events()); }
    void onSuspended(corgi::World&, bool suspended) override { audio_.setSuspended(suspended); }

private:
    AudioService& audio_;
    const newfoundland::Platform& platform_;
};

// Runs once everything has moved, started, and ended.
class EndAudioFrame final : public corgi::System {
public:
    explicit EndAudioFrame(AudioService& audio) : audio_(audio) {}
    Phase phase() const override { return Phase::Structure; }
    int order() const override { return 1000; }
    void run(corgi::World&, const corgi::FrameTime& time) override { audio_.endFrame(time); }

private:
    AudioService& audio_;
};

}  // namespace

void BassetModule::registerTypes(collie::TypeRegistry& registry) {
    registry_ = &registry;
    registry.enum_<LoadMode>("AudioLoadMode")
        .description("How a sound is kept in memory.")
        .value("auto", LoadMode::Auto)
        .value("decoded", LoadMode::Decoded)
        .value("streamed", LoadMode::Streamed);
    registry.struct_<AudioClipSettings>("AudioClipSettings")
        .description("Import settings of a sound.")
        .property("mode", &AudioClipSettings::mode,
                  Attr::tooltip("decoded starts quickly, and streamed needs little memory. auto streams anything longer "
                                "than 10 seconds"))
        .property("loopStart", &AudioClipSettings::loopStart, Attr::min(0),
                  Attr::tooltip("Seconds. A looping sound returns here, so a track can have an introduction"));

    registry.enum_<Falloff>("AudioFalloff")
        .description("How a sound gets quieter with the distance.")
        .value("linear", Falloff::Linear)
        .value("smooth", Falloff::Smooth);

    registry.struct_<FadeOptions>("FadeOptions")
        .description("How a sound starts or stops.")
        .property("fade", &FadeOptions::fade, Attr::tooltip("Seconds from silence, or until it"));
    registry.struct_<PlayOnceOptions>("PlayOnceOptions")
        .description("How Audio.playOnce plays a sound.")
        .property("volume", &PlayOnceOptions::volume, Attr::tooltip("From 0 to 1"))
        .property("pitch", &PlayOnceOptions::pitch, Attr::tooltip("From 0.25 to 4. Also changes the speed"))
        .property("group", &PlayOnceOptions::group, Attr::tooltip("The group that controls its volume"))
        .property("priority", &PlayOnceOptions::priority,
                  Attr::tooltip("Higher values are kept when too many sounds play"))
        .property("position", &PlayOnceOptions::position,
                  Attr::tooltip("Where the sound is in the world. Without it, the sound is equally loud everywhere"))
        .property("minDistance", &PlayOnceOptions::minDistance, Attr::tooltip("World units. Full volume up to here"))
        .property("maxDistance", &PlayOnceOptions::maxDistance, Attr::tooltip("World units. Silent from here on"))
        .property("falloff", &PlayOnceOptions::falloff, Attr::tooltip("smooth gets quieter quickly at first"))
        .property("panStrength", &PlayOnceOptions::panStrength,
                  Attr::tooltip("From 0, which keeps the sound in the middle, to 1"));
    registry.struct_<MusicOptions>("MusicOptions")
        .description("How Audio.playMusic plays a track.")
        .property("fade", &MusicOptions::fade,
                  Attr::tooltip("Seconds. If empty, 1 to replace other music, and otherwise 0"))
        .property("loop", &MusicOptions::loop, Attr::tooltip("Whether it repeats until it is stopped"));

    registry.component<AudioSource>("AudioSource")
        .category("Audio")
        .description("Plays one sound at a time.")
        .property("clip", &AudioSource::clip, &AudioSource::setClip, Attr::tooltip("The sound"))
        .property("group", &AudioSource::group, &AudioSource::setGroup,
                  Attr::tooltip("The group that controls its volume, such as \"effects\", \"music\", or \"ui\""))
        .property("volume", &AudioSource::volume, &AudioSource::setVolume, Attr::min(0), Attr::max(1),
                  Attr::tooltip("How loud it is"))
        .property("pitch", &AudioSource::pitch, &AudioSource::setPitch, Attr::min(0.25), Attr::max(4),
                  Attr::tooltip("Higher or lower. Also changes the speed"))
        .property("loop", &AudioSource::loop, &AudioSource::setLoop, Attr::tooltip("Repeats until it is stopped"))
        .property("playOnStart", &AudioSource::playOnStart, &AudioSource::setPlayOnStart,
                  Attr::tooltip("Starts by itself"))
        .property("priority", &AudioSource::priority, &AudioSource::setPriority,
                  Attr::tooltip("Higher values are kept when too many sounds play"))
        .property("positional", &AudioSource::positional, &AudioSource::setPositional,
                  Attr::tooltip("Volume and side depend on the place of the object"))
        .property("minDistance", &AudioSource::minDistance, &AudioSource::setMinDistance, Attr::min(0),
                  Attr::tooltip("World units. A positional sound has its full volume up to here"))
        .property("maxDistance", &AudioSource::maxDistance, &AudioSource::setMaxDistance, Attr::min(0),
                  Attr::tooltip("World units. A positional sound is silent from here on"))
        .property("falloff", &AudioSource::falloff, &AudioSource::setFalloff,
                  Attr::tooltip("smooth gets quieter quickly at first"))
        .property("panStrength", &AudioSource::panStrength, &AudioSource::setPanStrength, Attr::min(0), Attr::max(1),
                  Attr::tooltip("0 keeps a positional sound in the middle"))
        .property("time", &AudioSource::time, &AudioSource::setTime, Attr::transient(),
                  Attr::tooltip("The position in seconds. 0 without a sound"))
        .method("play", &AudioSource::play, {"options"},
                "Starts the sound from its beginning. { fade = 0.5 } fades it in.")
        .method("stop", &AudioSource::stop, {"options"}, "Stops the sound. { fade = 0.5 } fades it out.")
        .method("pause", &AudioSource::pause, {}, "Stops the sound for now. It keeps its position.")
        .method("resume", &AudioSource::resume, {}, "Continues after a pause.")
        .method("fadeTo", &AudioSource::fadeTo, {"volume", "seconds"}, "Changes the volume gradually.")
        .method("isPlaying", &AudioSource::isPlaying, {}, "False when stopped, paused, or finished.");

    registry.component<AudioListener>("AudioListener")
        .category("Audio")
        .description("Hears positional sounds, in place of the camera. The one that was enabled last is used.");

    registry.event<SoundFinished>("SoundFinished")
        .description("Sent to the object of an AudioSource when its sound has ended by itself.")
        .property("source", &SoundFinished::source, Attr::tooltip("The AudioSource"))
        .property("clip", &SoundFinished::clip, Attr::tooltip("The sound that has ended"));

    registry.service<AudioService>("Audio")
        .description("Music, sounds without an object, and the volume of groups.")
        .method("playOnce", &AudioService::playOnce, {"clip", "options"},
                "Plays a sound that no object owns, so it is heard to its end.")
        .method("playMusic", &AudioService::playMusic, {"clip", "options"},
                "Plays music in place of the current track, also during a change of scene. Does nothing if the clip is "
                "already playing.")
        .method("stopMusic", &AudioService::stopMusic, {"options"}, "Fades out the music, over 1 second by default.")
        .method("volume", &AudioService::volume, {"group"},
                "The volume of a group from 0 to 1. \"master\" affects everything.")
        .method("setVolume", &AudioService::setVolume, {"group", "volume"},
                "Changes the volume of a group, from 0 to 1. \"master\" affects everything.");
}

void BassetModule::registerLoaders(labrador::AssetManager& assets) {
    library_ = std::make_shared<MixerLibrary>();
    assets.addLoader<AudioClip>("audio", {".wav", ".ogg"}, std::make_unique<AudioClipLoader>(library_, *registry_),
                                "AudioClipSettings");
}

Result<void> BassetModule::configure(const collie::Value& section) {
    MUTT_TRY_ASSIGN(settings_, readAudioSettings(section));
    return {};
}

void BassetModule::addSystems(corgi::World& world) {
    auto& audio = world.addService<AudioService>(world, library_, settings_,
                                                 platform_.hasSound() ? AudioOutput::Device : AudioOutput::None);
    world.addSystem<BeginAudioFrame>(audio, platform_);
    world.addSystem<EndAudioFrame>(audio);
}

}  // namespace mutt::basset
