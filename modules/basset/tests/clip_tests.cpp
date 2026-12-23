#include <catch2/generators/catch_generators.hpp>

#include "audio_fixture.h"

using namespace mutt;
using namespace mutt::basset;
using namespace mutt::basset::test;

TEST_CASE("a short sound is unpacked when it is loaded, and a long one while it plays") {
    Audio f;

    const auto brief = f.add("brief.wav", constant(0.5f, 1.0));
    const auto longer = f.add("longer.wav", constant(0.5f, 11.0));

    REQUIRE(brief);
    CHECK_FALSE(brief->streamed());
    CHECK(brief->duration() == Approx(1.0));
    REQUIRE(longer);
    CHECK(longer->streamed());
    CHECK(longer->duration() == Approx(11.0));
}

TEST_CASE("the import settings decide how a sound is kept") {
    Audio f;

    const auto streamed = f.add("streamed.wav", constant(0.5f, 1.0), R"({"mode": "streamed"})");
    const auto decoded = f.add("decoded.wav", constant(0.5f, 11.0), R"({"mode": "decoded"})");

    REQUIRE(streamed);
    CHECK(streamed->streamed());
    REQUIRE(decoded);
    CHECK_FALSE(decoded->streamed());
}

TEST_CASE("a ten-minute track in Ogg Vorbis takes no more memory than its file") {
    Audio f;

    const auto track = f.addFile("ten_minutes.ogg");

    REQUIRE(track);
    CHECK(track->duration() == Approx(600.0));
    CHECK(track->streamed());
    CHECK(track->memory() == std::filesystem::file_size(f.folder + "/ten_minutes.ogg"));
}

TEST_CASE("an Ogg Vorbis file sounds the same whether it is unpacked before or while it plays") {
    const auto listen = [](const char* settings) {
        Audio f;
        REQUIRE(f.service().playOnce(f.addFile("loop_comments.ogg", settings), {}).ok());
        f.run(50);
        return f.heard;
    };

    const std::vector<float> decoded = listen(R"({"mode": "decoded"})");
    const std::vector<float> streamed = listen(R"({"mode": "streamed"})");

    CHECK(*std::ranges::max_element(decoded) > 0.05f);
    CHECK(decoded == streamed);
}

TEST_CASE("a file with loops in its comments still ends when it should not loop") {
    Audio f;
    const char* mode = GENERATE(R"({"mode": "decoded"})", R"({"mode": "streamed"})");
    const auto clip = f.addFile("loop_comments.ogg", mode);
    REQUIRE(clip);
    CHECK(clip->duration() == Approx(1.0));
    AudioSource& source = f.source(clip);

    REQUIRE(source.play().ok());
    f.run(59);
    CHECK(source.isPlaying());
    f.run(3);

    CHECK_FALSE(source.isPlaying());
    CHECK(Audio::finished(source) == 1);
}

TEST_CASE("files that are not sounds are refused") {
    Audio f;

    CHECK_FALSE(f.add("empty.wav", ""));
    CHECK_FALSE(f.add("text.wav", "this is not a sound"));
    CHECK_FALSE(f.add("text.ogg", std::string(100, 'x')));
    CHECK_FALSE(f.add("silent.wav", wav({})));
    CHECK_FALSE(f.add("loop.wav", constant(0.5f, 1.0), R"({"loopStart": 1})"));

    CHECK(f.log->contains("not a sound in a supported format"));
    CHECK(f.log->contains("loopStart must be a time within the sound"));
}
