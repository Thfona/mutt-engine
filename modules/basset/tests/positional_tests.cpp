#include <catch2/generators/catch_generators.hpp>

#include "audio_fixture.h"
#include "mutt/basset/audio_listener.h"

using namespace mutt;
using namespace mutt::basset;
using namespace mutt::basset::test;

namespace {

constexpr float volume = 0.25f;

// A sound that is the same throughout, and a camera at the origin.
struct Place : Audio {
    AudioSource& sound;
    Ear camera{};

    explicit Place(const std::string& section = "{}")
        : Audio(section), sound(source(add("a.wav", constant(volume, 20.0)))) {
        service().setCamera([this] { return std::optional(camera); });
        sound.setPositional(true);
        REQUIRE(sound.play().ok());
    }
    // The volume of both sides once the sound has been there for a frame.
    Sides at(Vec2 position) {
        sound.gameObject().transform().setPosition(position);
        run(2);
        return {level() / volume, rightLevel() / volume};
    }
};

float loudness(Sides sides) { return std::sqrt((sides.left * sides.left + sides.right * sides.right) / 2.0f); }

}  // namespace

TEST_CASE("the volume falls from the smallest to the largest distance") {
    const DistanceSettings linear{.minDistance = 2, .maxDistance = 10};
    const DistanceSettings smooth{.minDistance = 2, .maxDistance = 10, .falloff = Falloff::Smooth};
    for (const auto& settings : {linear, smooth}) {
        CHECK(volumeAt(0, settings) == 1.0f);
        CHECK(volumeAt(2, settings) == 1.0f);
        CHECK(volumeAt(10, settings) == 0.0f);
        CHECK(volumeAt(50, settings) == 0.0f);
    }
    CHECK(volumeAt(4, linear) == Approx(0.75f));
    CHECK(volumeAt(4, smooth) == Approx(0.5625f));
}

TEST_CASE("a sound whose distances are equal or reversed is either loud or silent") {
    const DistanceSettings settings{.minDistance = 5, .maxDistance = GENERATE(5.0f, 3.0f, 0.0f)};
    CHECK(volumeAt(settings.maxDistance + 0.1f, settings) == 0.0f);
    CHECK(volumeAt(settings.maxDistance, settings) == 0.0f);
    const Sides sides = sidesOf({0, 0}, {}, settings);
    CHECK((std::isfinite(sides.left) && std::isfinite(sides.right)));
}

TEST_CASE("a source that passes the listener rises and falls, and moves from one side to the other") {
    Place f;
    for (float x = -22.0f; x <= 22.0f; x += 4.0f) {
        INFO("at " << x);
        const Sides sides = f.at({x, 0});
        CHECK(loudness(sides) == Approx(volumeAt(std::abs(x), {})).margin(0.001));
        if (std::abs(x) < 20.0f) {
            CHECK((x < 0 ? sides.left > sides.right : sides.right > sides.left));
        }
    }
    const Sides middle = f.at({0, 1});
    CHECK(middle.left == Approx(1.0f).margin(0.001));
    CHECK(middle.right == Approx(1.0f).margin(0.001));
    CHECK(f.at({19.9f, 0}).left < 0.001f);
    CHECK(f.sound.isPlaying());
}

TEST_CASE("a turned camera turns the sound") {
    Place f;
    const Sides right = f.at({5, 0});
    f.camera.rotation = 180.0f;
    const Sides turned = f.at({5, 0});
    CHECK(turned.left == Approx(right.right).margin(0.001));
    CHECK(turned.right == Approx(right.left).margin(0.001));
    f.camera.rotation = 90.0f;  // counterclockwise, so what is above is on the right
    const Sides above = f.at({0, 5});
    CHECK(above.right == Approx(right.right).margin(0.001));
}

TEST_CASE("without panning, a sound stays in the middle") {
    Place f;
    REQUIRE(f.sound.setPanStrength(0.0f).ok());
    const Sides sides = f.at({11, 0});
    CHECK(sides.left == Approx(0.5f).margin(0.001));
    CHECK(sides.right == Approx(0.5f).margin(0.001));
}

TEST_CASE("the listener that was enabled last hears in place of the camera") {
    Place f;
    const auto listener = [&](float x) {
        GameObject& object = *f.world->scene().createObject("Listener");
        object.transform().setPosition({x, 0});
        AudioListener* created = object.addComponent<AudioListener>();
        f.run();
        return created;
    };
    CHECK(loudness(f.at({100, 0})) == 0.0f);
    AudioListener* first = listener(100);
    CHECK(loudness(f.at({100, 0})) == Approx(1.0f).margin(0.001));
    AudioListener* second = listener(-100);
    CHECK(loudness(f.at({100, 0})) == 0.0f);

    first->setEnabled(false);
    first->setEnabled(true);
    CHECK(loudness(f.at({100, 0})) == Approx(1.0f).margin(0.001));
    first->gameObject().destroy();
    CHECK(loudness(f.at({100, 0})) == 0.0f);
    CHECK(loudness(f.at({-100, 0})) == Approx(1.0f).margin(0.001));
    second->setEnabled(false);
    CHECK(loudness(f.at({0, 0})) == Approx(1.0f).margin(0.001));
}

TEST_CASE("a sound that jumps changes without a click") {
    Place f;
    f.at({0, 0});
    f.sound.gameObject().transform().setPosition({40, 0});
    f.run();
    REQUIRE(f.level() == 0.0f);
    float last = volume;
    float largest = 0.0f;
    for (const float sample : f.heard) {
        largest = std::max(largest, std::abs(sample - last));
        last = sample;
    }
    CHECK(largest < volume * 0.01f);
}

TEST_CASE("a sound that starts far away is not heard for a moment") {
    Place f;
    const auto clip = f.sound.clip();
    REQUIRE(f.sound.stop().ok());
    f.run(2);
    REQUIRE(f.service().playOnce(clip, PlayOnceOptions{.position = Vec2{0, 0}}).ok());
    f.run(2);
    CHECK(f.level() == Approx(volume));
    REQUIRE(f.sound.play().ok());
    f.at({100, 0});
    CHECK(f.level() == Approx(volume));

    REQUIRE(f.service().playOnce(clip, PlayOnceOptions{.position = Vec2{50, 0}}).ok());
    f.run();
    CHECK(std::ranges::all_of(f.heard, [](float sample) { return sample == Approx(volume); }));
}

TEST_CASE("a sound without a place is as loud as before, also on a voice that had one") {
    Place f(R"({"voices": 1})");
    f.at({5, 0});
    f.sound.setPositional(false);
    f.run(2);
    CHECK(f.level() == Approx(volume));
    CHECK(f.rightLevel() == Approx(volume));
    REQUIRE(f.service().playOnce(f.sound.clip(), PlayOnceOptions{}).ok());
    f.run(2);
    CHECK(f.level() == Approx(volume));
}

TEST_CASE("a sound that is out of reach goes on, and gives up its voice first") {
    Place f(R"({"voices": 2})");
    f.sound.setPriority(5);
    const double before = f.sound.time();
    f.at({100, 0});
    CHECK(f.sound.time() > before);
    AudioSource& near = f.source(f.sound.clip(), "Near");
    REQUIRE(near.play().ok());

    REQUIRE(f.service().playOnce(f.sound.clip(), PlayOnceOptions{}).ok());
    CHECK_FALSE(f.sound.isPlaying());
    CHECK(near.isPlaying());
    // Nothing that is heard is replaced by something that is not.
    REQUIRE(f.sound.play().ok());
    CHECK_FALSE(f.sound.isPlaying());
    CHECK(near.isPlaying());
}

TEST_CASE("distances and options that make no sense are refused") {
    Place f;
    CHECK_FALSE(f.sound.setMinDistance(-1).ok());
    CHECK_FALSE(f.sound.setMaxDistance(std::nanf("")).ok());
    CHECK_FALSE(f.sound.setPanStrength(1.5f).ok());
    CHECK_FALSE(f.service().playOnce(f.sound.clip(), PlayOnceOptions{.position = Vec2{0, 0}, .minDistance = -1}).ok());
    CHECK(f.sound.problem().empty());
    REQUIRE(f.sound.setMinDistance(30).ok());
    CHECK_FALSE(f.sound.problem().empty());
}
