#include <catch2/generators/catch_generators.hpp>

#include "audio_fixture.h"

using namespace mutt;
using namespace mutt::basset;
using namespace mutt::basset::test;

namespace {

float highest(const std::vector<float>& samples) { return *std::ranges::max_element(samples); }
float lowest(const std::vector<float>& samples) { return *std::ranges::min_element(samples); }

// Rises steadily, so that every sample shows its position.
std::vector<float> ramp(int samples) {
    std::vector<float> result(static_cast<std::size_t>(samples));
    for (int i = 0; i < samples; ++i) {
        result[static_cast<std::size_t>(i)] = static_cast<float>(i) / static_cast<float>(samples);
    }
    return result;
}

}  // namespace

TEST_CASE("a source plays its sound to the end and says that it finished") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(0.5f, 0.1)));
    CHECK_FALSE(source.isPlaying());

    REQUIRE(source.play().ok());
    CHECK(source.isPlaying());
    f.run(5);
    CHECK(f.level() == Approx(0.5f));
    CHECK(source.time() == Approx(5 * frameTime).margin(0.03));
    f.run(3);

    CHECK_FALSE(source.isPlaying());
    CHECK(f.level() == 0.0f);
    CHECK(Audio::finished(source) == 1);
    CHECK(source.time() == 0.0);
}

TEST_CASE("a sound continues from where it was paused") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", wav(ramp(frequency))));
    REQUIRE(source.play().ok());
    f.run(30);
    const float before = f.level();
    const double time = source.time();

    source.pause();
    f.run(20);
    CHECK_FALSE(source.isPlaying());
    CHECK(f.level() == 0.0f);
    CHECK(source.time() == time);

    source.resume();
    CHECK(source.isPlaying());
    f.run();
    CHECK(f.heard.front() == Approx(before).margin(0.001));
    CHECK(Audio::finished(source) == 0);
}

TEST_CASE("playing again starts over, and stopping does not count as finished") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", wav(ramp(frequency))));
    REQUIRE(source.play().ok());
    f.run(30);

    REQUIRE(source.play().ok());
    f.run();
    CHECK(f.heard.front() < 0.001f);

    REQUIRE(source.stop().ok());
    CHECK_FALSE(source.isPlaying());
    f.run(2);
    CHECK(highest(f.heard) == 0.0f);
    CHECK(Audio::finished(source) == 0);
}

TEST_CASE("the position of a sound can be changed") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", wav(ramp(frequency))));
    REQUIRE(source.setTime(0.5).ok());
    CHECK(source.time() == 0.0);
    REQUIRE(source.play().ok());

    REQUIRE(source.setTime(0.5).ok());
    CHECK(source.time() == Approx(0.5));
    f.run();
    CHECK(f.heard.front() == Approx(0.5f).margin(0.001));

    REQUIRE(source.setTime(100.0).ok());
    f.run(2);
    CHECK_FALSE(source.isPlaying());
}

TEST_CASE("a sound fades in and out") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(0.8f, 5.0)));

    REQUIRE(source.play(FadeOptions{0.5f}).ok());
    f.run(15);
    CHECK(f.level() == Approx(0.4f).margin(0.01));
    f.run(30);
    CHECK(f.level() == Approx(0.8f));

    REQUIRE(source.stop(FadeOptions{0.5f}).ok());
    CHECK_FALSE(source.isPlaying());
    f.run(15);
    CHECK(f.level() == Approx(0.4f).margin(0.01));
    f.run(20);
    CHECK(f.level() == 0.0f);
    CHECK(Audio::finished(source) == 0);
}

TEST_CASE("a paused sound that is stopped with a fade ends at once") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(0.8f, 5.0)));
    REQUIRE(source.play().ok());
    f.run();
    source.pause();

    REQUIRE(source.stop(FadeOptions{0.5f}).ok());
    source.resume();
    f.run(2);

    CHECK(highest(f.heard) == 0.0f);
}

TEST_CASE("the volume of a source can change gradually") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(1.0f, 5.0)));
    REQUIRE(source.play().ok());

    REQUIRE(source.fadeTo(0.0f, 1.0f).ok());
    f.run(30);
    CHECK(source.volume() == Approx(0.5f).margin(0.02));
    CHECK(f.level() == Approx(0.5f).margin(0.02));
    f.run(31);

    CHECK(source.volume() == 0.0f);
    CHECK(source.isPlaying());
    CHECK_FALSE(source.fadeTo(1.5f, 1.0f).ok());
    CHECK_FALSE(source.fadeTo(0.5f, -1.0f).ok());
}

TEST_CASE("a higher pitch plays a sound faster") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(0.5f, 1.0)));
    REQUIRE(source.setPitch(2.0f).ok());

    REQUIRE(source.play().ok());
    f.run(28);
    CHECK(source.isPlaying());
    f.run(5);

    CHECK_FALSE(source.isPlaying());
    CHECK_FALSE(source.setPitch(5.0f).ok());
}

TEST_CASE("a looping sound joins without a gap") {
    Audio f;
    // One second that ends as it starts, and a loop that skips the first quarter.
    const bool introduction = GENERATE(false, true);
    const bool streamed = GENERATE(false, true);
    std::vector<float> samples(static_cast<std::size_t>(frequency), 0.5f);
    std::fill_n(samples.begin(), frequency / 4, introduction ? 0.25f : 0.5f);
    std::string settings = R"({"mode": ")" + std::string(streamed ? "streamed" : "decoded") + "\"";
    settings += introduction ? R"(, "loopStart": 0.25})" : "}";
    AudioSource& source = f.source(f.add("a.wav", wav(samples), settings));
    source.setLoop(true);
    REQUIRE(source.play().ok());

    f.run(30);
    f.run(200);
    CHECK(source.isPlaying());
    CHECK(lowest(f.heard) == Approx(0.5f));
    CHECK(highest(f.heard) == Approx(0.5f));

    source.setLoop(false);
    f.run(61);
    CHECK_FALSE(source.isPlaying());
    CHECK(Audio::finished(source) == 1);
}

TEST_CASE("32 sources are heard together") {
    Audio f;
    const auto clip = f.add("a.wav", constant(0.02f, 1.0));
    std::vector<AudioSource*> sources;
    for (int i = 0; i < 32; ++i) {
        sources.push_back(&f.source(clip));
    }

    for (AudioSource* source : sources) {
        REQUIRE(source->play().ok());
    }
    f.run(30);

    CHECK(lowest(f.heard) == Approx(0.64f));
    CHECK(highest(f.heard) == Approx(0.64f));
}

TEST_CASE("when every voice is busy, the least important sound gives way, and among equals the quietest") {
    Audio f(R"({"voices": 3})");
    const auto clip = f.add("a.wav", constant(0.1f, 5.0));
    AudioSource& important = f.source(clip);
    AudioSource& loud = f.source(clip);
    AudioSource& quiet = f.source(clip);
    important.setPriority(5);
    REQUIRE(important.setVolume(0.1f).ok());
    REQUIRE(quiet.setVolume(0.5f).ok());
    for (AudioSource* source : {&important, &loud, &quiet}) {
        REQUIRE(source->play().ok());
    }
    AudioSource& next = f.source(clip);
    next.setPriority(1);

    REQUIRE(next.play().ok());
    CHECK(next.isPlaying());
    CHECK_FALSE(quiet.isPlaying());
    CHECK(loud.isPlaying());

    next.setPriority(5);
    loud.setPriority(5);
    f.run();
    REQUIRE(quiet.play().ok());
    CHECK_FALSE(quiet.isPlaying());
    CHECK(important.isPlaying());
    CHECK(next.isPlaying());
    CHECK(Audio::finished(quiet) == 0);
}

TEST_CASE("a new sound takes the voice of one that has just ended") {
    Audio f(R"({"voices": 1})");
    AudioSource& first = f.source(f.add("a.wav", constant(0.1f, frameTime / 2)));
    AudioSource& second = f.source(f.add("b.wav", constant(0.1f, 1.0)));
    first.setPriority(10);
    REQUIRE(first.play().ok());
    f.run();

    REQUIRE(second.play().ok());
    f.run();

    CHECK(second.isPlaying());
    CHECK(Audio::finished(first) == 1);
}

TEST_CASE("volumes of the source, its group, and all sounds multiply") {
    Audio f(R"({"groups": {"effects": {"volume": 0.5}, "voice": {}}})");
    const auto clip = f.add("a.wav", constant(0.4f, 5.0));
    AudioSource& effect = f.source(clip);
    AudioSource& voice = f.source(clip);
    REQUIRE(voice.setGroup("voice").ok());
    REQUIRE(effect.play().ok());
    f.run();
    CHECK(f.level() == Approx(0.2f));

    REQUIRE(voice.play().ok());
    f.run();
    CHECK(f.level() == Approx(0.6f));

    REQUIRE(f.service().setVolume("effects", 0.0f).ok());
    f.run();
    CHECK(f.level() == Approx(0.4f));

    REQUIRE(f.service().setVolume("master", 0.5f).ok());
    REQUIRE(voice.setVolume(0.5f).ok());
    f.run();
    CHECK(f.level() == Approx(0.1f));

    CHECK(*f.service().volume("effects") == 0.0f);
    CHECK(*f.service().volume("master") == 0.5f);
    CHECK_FALSE(f.service().volume("nothing").ok());
    CHECK_FALSE(f.service().setVolume("nothing", 0.5f).ok());
    CHECK_FALSE(f.service().setVolume("effects", 2.0f).ok());
}

TEST_CASE("a source with an unknown group is reported and does not play") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(0.4f, 5.0)));
    REQUIRE(source.setGroup("nothing").ok());

    CHECK(source.problem().find("nothing") != std::string::npos);
    CHECK_FALSE(source.play().ok());

    REQUIRE(source.setGroup("effects").ok());
    CHECK(source.problem().empty());
    REQUIRE(source.play().ok());
    CHECK_FALSE(source.setGroup("nothing").ok());
    CHECK(source.group() == "effects");
}

TEST_CASE("invalid audio settings are refused") {
    Audio f;
    const char* section = GENERATE(R"({"voices": 0})", R"({"voices": 1000})", R"({"groups": []})",
                                   R"({"groups": {"master": {}}})", R"({"groups": {"effects": {"volume": 2}}})",
                                   R"({"groups": {"effects": {"playsWhilePaused": 1}}})", R"({"muteWhenUnfocused": 1})");

    CHECK_FALSE(f.module.configure(*collie::parse(section)).ok());
}

TEST_CASE("unknown audio settings are ignored with a warning") {
    Audio f;
    REQUIRE(f.module.configure(*collie::parse(R"({"volume": 1, "groups": {"effects": {"loud": true}}})")).ok());
    CHECK(f.log->contains("\"volume\""));
    CHECK(f.log->contains("\"loud\""));
}

TEST_CASE("a pause of the game stops effects, but not music or objects that run while it is paused") {
    Audio f;
    AudioSource& effect = f.source(f.add("effect.wav", constant(0.1f, 5.0)));
    AudioSource& menu = f.source(f.add("menu.wav", constant(0.2f, 5.0)));
    menu.gameObject().setRunWhilePaused(true);
    REQUIRE(effect.play().ok());
    REQUIRE(menu.play().ok());
    REQUIRE(f.service().setVolume("music", 1.0f).ok());
    REQUIRE(f.service().playMusic(f.add("music.wav", constant(0.4f, 5.0)), {}).ok());
    f.run();
    CHECK(f.level() == Approx(0.7f));
    const double time = effect.time();

    f.pauseGame(true);
    f.run(10);
    CHECK(f.level() == Approx(0.6f));
    CHECK(effect.time() == Approx(time).margin(frameTime));
    // Starts once the game goes on.
    REQUIRE(f.service().playOnce(f.assets->load<AudioClip>("res://effect.wav"), {}).ok());
    f.run(10);
    CHECK(f.level() == Approx(0.6f));

    f.pauseGame(false);
    f.run(2);
    CHECK(f.level() == Approx(0.8f));
}

TEST_CASE("a fade goes on in a pause of the game if its sound does") {
    Audio f;
    AudioSource& effect = f.source(f.add("effect.wav", constant(0.1f, 5.0)), "Effect");
    AudioSource& music = f.source(f.add("music.wav", constant(0.1f, 5.0)), "Music");
    REQUIRE(music.setGroup("music").ok());
    REQUIRE(effect.play().ok());
    REQUIRE(music.play().ok());
    REQUIRE(effect.fadeTo(0.0f, 0.5f).ok());
    REQUIRE(music.fadeTo(0.0f, 0.5f).ok());

    f.pauseGame(true);
    f.run(40);

    CHECK(effect.volume() == 1.0f);
    CHECK(music.volume() == 0.0f);
    f.pauseGame(false);
    f.run(40);
    CHECK(effect.volume() == 0.0f);
}

TEST_CASE("the time scale does not change sounds") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(0.5f, 0.5)));
    REQUIRE(source.play().ok());
    f.time.delta = 0.0f;

    f.run(31);

    CHECK_FALSE(source.isPlaying());
}

TEST_CASE("disabling or destroying a source stops its sound, but not one without an object") {
    Audio f;
    const auto clip = f.add("a.wav", constant(0.1f, 5.0));
    AudioSource& disabled = f.source(clip);
    AudioSource& destroyed = f.source(clip);
    AudioSource& inactive = f.source(clip);
    for (AudioSource* source : {&disabled, &destroyed, &inactive}) {
        REQUIRE(source->play().ok());
    }
    PlayOnceOptions options;
    options.volume = 0.5f;
    REQUIRE(f.service().playOnce(clip, options).ok());
    f.run();
    CHECK(f.level() == Approx(0.35f));

    disabled.setEnabled(false);
    inactive.gameObject().setActive(false);
    destroyed.gameObject().destroy();
    f.run(2);

    CHECK(f.level() == Approx(0.05f));
    CHECK_FALSE(disabled.play().ok());
    CHECK_FALSE(inactive.play().ok());
}

TEST_CASE("a source can start by itself") {
    Audio f;
    const auto clip = f.add("a.wav", constant(0.1f, 5.0));
    GameObject& object = *f.world->scene().createObject("Object");
    AudioSource& source = *object.addComponent<AudioSource>();
    source.setClip(clip);
    source.setPlayOnStart(true);

    f.run(2);

    CHECK(source.isPlaying());
}

TEST_CASE("a handler can play the next sound when one has finished") {
    Audio f;
    AudioSource& source = f.source(f.add("a.wav", constant(0.1f, 0.05)));
    source.gameObject().getComponent<Listener>()->onFinished = [&] { CHECK(source.play().ok()); };
    REQUIRE(source.play().ok());

    f.run(30);

    CHECK(Audio::finished(source) >= 5);
    CHECK(source.gameObject().getComponent<Listener>()->finished <= 10);
}

TEST_CASE("music crosses over to another track without falling silent") {
    Audio f(R"({"groups": {"music": {"volume": 1}}})");
    const auto first = f.add("first.wav", constant(0.5f, 20.0));
    const auto second = f.add("second.wav", constant(0.5f, 20.0));
    const auto third = f.add("third.wav", constant(0.25f, 20.0));
    REQUIRE(f.service().playMusic(first, {}).ok());
    f.run();
    CHECK(f.heard.front() == Approx(0.5f));

    REQUIRE(f.service().playMusic(second, {}).ok());
    f.run(90);
    CHECK(lowest(f.heard) == Approx(0.5f).margin(0.01));
    CHECK(highest(f.heard) == Approx(0.5f).margin(0.01));

    MusicOptions fast;
    fast.fade = 0.1f;
    REQUIRE(f.service().playMusic(third, fast).ok());
    f.run(10);
    CHECK(f.level() == Approx(0.25f));

    REQUIRE(f.service().stopMusic({}).ok());
    f.run(30);
    CHECK(f.level() == Approx(0.125f).margin(0.01));
    f.run(35);
    CHECK(f.level() == 0.0f);
}

TEST_CASE("playing the current music again changes nothing, unless it is ending") {
    Audio f(R"({"groups": {"music": {"volume": 1}}})");
    const auto track = f.add("track.wav", wav(ramp(frequency)));
    REQUIRE(f.service().playMusic(track, {}).ok());
    f.run(30);

    REQUIRE(f.service().playMusic(track, {}).ok());
    f.run();
    CHECK(f.level() > 0.4f);

    REQUIRE(f.service().stopMusic(FadeOptions{0.2f}).ok());
    REQUIRE(f.service().playMusic(track, {}).ok());
    f.run(15);
    f.run(30);
    CHECK(f.level() > 0.3f);
}

TEST_CASE("music repeats unless it is told otherwise") {
    Audio f;
    const auto track = f.add("track.wav", constant(0.5f, 0.5));
    const bool loop = GENERATE(true, false);
    MusicOptions options;
    options.loop = loop;

    REQUIRE(f.service().playMusic(track, options).ok());
    f.run(60);

    CHECK((f.level() > 0.0f) == loop);
}

TEST_CASE("music goes on during a change of scene, and does not take the voice of a sound") {
    Audio f(R"({"voices": 1, "groups": {"music": {"volume": 1}}})");
    REQUIRE(f.service().playMusic(f.add("track.wav", constant(0.5f, 20.0)), {}).ok());
    REQUIRE(f.service().playOnce(f.add("a.wav", constant(0.1f, 0.5)), {}).ok());
    f.run();
    CHECK(f.level() == Approx(0.6f));

    REQUIRE(f.world->loadSceneText(R"({"format": "mutt.scene", "version": 1, "objects": []})", "next.scene").ok());
    f.run(60);

    CHECK(f.level() == Approx(0.5f));
}

TEST_CASE("sounds fall silent without the focus only if the project asks for it") {
    const bool mutes = GENERATE(true, false);
    Audio f(mutes ? R"({"muteWhenUnfocused": true})" : "{}");
    REQUIRE(f.service().playOnce(f.add("a.wav", constant(0.5f, 20.0)), {}).ok());

    f.platform.push(WindowFocusEvent{.focused = false});
    f.run();
    CHECK(f.level() == Approx(mutes ? 0.0f : 0.5f));

    f.platform.push(WindowFocusEvent{.focused = true});
    f.run();
    CHECK(f.level() == Approx(0.5f));
}

TEST_CASE("a missing file is an error only if there never was one") {
    Audio f;
    AudioSource& source = f.source({});
    CHECK_FALSE(source.play().ok());
    CHECK_FALSE(f.service().playOnce({}, {}).ok());
    CHECK_FALSE(f.service().playMusic({}, {}).ok());

    source.setClip(f.assets->load<AudioClip>("res://missing.wav"));
    CHECK(source.play().ok());
    CHECK(f.service().playMusic(f.assets->load<AudioClip>("res://missing.wav"), {}).ok());

    CHECK_FALSE(source.isPlaying());
}

TEST_CASE("a sound that is not used any more is unloaded, even right after it was heard") {
    Audio f;
    REQUIRE(f.service().playOnce(f.add("a.wav", constant(0.5f, 0.1)), {}).ok());
    f.assets->collect();
    CHECK(f.assets->loadedCount() == 1);

    f.run(10);
    f.assets->collect();

    CHECK(f.assets->loadedCount() == 0);
}
