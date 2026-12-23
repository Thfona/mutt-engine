#include "mutt/basset/clip_player.h"

#include "audio_fixture.h"

using namespace mutt;
using namespace mutt::basset;
using namespace mutt::basset::test;

TEST_CASE("a clip is played on its own, from any time to its end") {
    Audio f;
    ClipPlayer player(AudioOutput::None);
    const auto clip = f.add("a.wav", constant(0.5f, 1.0));
    CHECK_FALSE(player.isPlaying());

    REQUIRE(player.play(clip).ok());
    player.update(0.25);
    CHECK(player.isPlaying());
    CHECK(player.time() == Approx(0.25).margin(0.05));

    REQUIRE(player.play(clip, 0.75).ok());
    CHECK(player.time() == Approx(0.75).margin(0.05));
    player.update(0.5);
    player.update(0.1);
    CHECK_FALSE(player.isPlaying());
    CHECK(player.time() == 0.0);
}

TEST_CASE("a clip that is played can be stopped, and one that is missing is an error") {
    Audio f;
    ClipPlayer player(AudioOutput::None);
    REQUIRE(player.play(f.add("a.wav", constant(0.5f, 1.0))).ok());
    player.stop();
    CHECK_FALSE(player.isPlaying());
    CHECK_FALSE(player.play({}).ok());
}
