#include <chrono>
#include <format>
#include <thread>

#include "project_fixture.h"

using namespace mutt;
using namespace mutt::labrador;
using namespace mutt::labrador::test;

namespace {

// Runs frames until the load is ready, and returns how many.
int finish(AssetManager& assets, const AssetLoad& load, const LoadLimits& limits = {.seconds = 1.0}) {
    int frames = 0;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!load.isReady() && std::chrono::steady_clock::now() < end) {
        assets.updateLoading(limits);
        ++frames;
        std::this_thread::yield();
    }
    REQUIRE(load.isReady());
    return frames;
}

}  // namespace

TEST_CASE("assets are loaded in the background, together with those they need") {
    Project project;
    project.write("a.txt", "include res://b.txt");
    project.write("b.txt", "include res://c.txt");
    project.write("c.txt", "c");
    const auto assets = project.open();
    const std::vector<std::string> paths{"res://a.txt"};

    const auto load = assets->loadAsync(paths);
    CHECK_FALSE(load->isReady());
    CHECK(load->progress() == 0.0f);
    float before = 0.0f;
    bool neverBack = true;
    for (int i = 0; i < 100 && !load->isReady(); ++i) {
        assets->updateLoading();
        neverBack = neverBack && load->progress() >= before;
        before = load->progress();
    }

    CHECK(load->isReady());
    CHECK(load->progress() == 1.0f);
    CHECK(neverBack);
    CHECK(load->errors().empty());
    CHECK(project.loader->decodes == 3);
    const auto a = assets->load<Text>("res://a.txt");
    REQUIRE(a);
    CHECK(a->includes.at(0)->includes.at(0)->text == "c");
    CHECK(project.loader->decodes == 3);
}

TEST_CASE("assets that were loaded on other threads are the same as those loaded at once") {
    Project project;
    std::vector<std::string> paths;
    for (int i = 0; i < 200; ++i) {
        project.write(std::format("{}.txt", i), i % 5 == 0 ? std::string("a file") : std::format("include res://{}.txt", i - 1));
        paths.push_back(std::format("res://{}.txt", i));
    }
    const auto expected = project.open();
    const auto assets = project.manager();
    REQUIRE(assets->openIndex(IndexSource::Saved).ok());
    std::vector<std::string> texts;
    for (const std::string& path : paths) {
        texts.push_back(expected->load<Text>(path)->text);
    }

    auto threaded = std::unique_ptr<AssetManager>();
    {
        JobSystem jobs(4);
        threaded = project.manager("game", &jobs);
        REQUIRE(threaded->openIndex(IndexSource::Saved).ok());
        const auto load = threaded->loadAsync(paths);
        finish(*threaded, *load);
        CHECK(load->errors().empty());
        CHECK(project.loader->decodes == 200);
        for (std::size_t i = 0; i < paths.size(); ++i) {
            CHECK(threaded->load<Text>(paths[i])->text == texts[i]);
        }
    }
}

TEST_CASE("asking for an asset that is still loading finishes it at once, without loading it twice") {
    Project project;
    project.write("a.txt", "include res://b.txt");
    project.write("b.txt", "b");
    const std::vector<std::string> paths{"res://a.txt"};
    for (int frames = 0; frames < 4; ++frames) {
        INFO("after " << frames << " frames");
        const auto assets = project.open();
        const auto load = assets->loadAsync(paths);
        for (int i = 0; i < frames; ++i) {
            assets->updateLoading({.seconds = 0.0});
        }

        const auto a = assets->load<Text>("res://a.txt");

        REQUIRE(a);
        CHECK(a->includes.at(0)->text == "b");
        finish(*assets, *load);
        CHECK(project.loader->decodes == 2);
        CHECK(project.log->count(beagle::Severity::Error) == 0);
    }
}

TEST_CASE("one asset that fails does not stop the others") {
    Project project;
    project.write("good.txt", "good");
    project.write("bad.txt", "broken");
    const auto assets = project.open();
    const std::vector<std::string> paths{"res://bad.txt", "res://missing.txt", "res://good.txt"};

    const auto load = assets->loadAsync(paths);
    finish(*assets, *load);

    REQUIRE(load->errors().size() == 2);
    CHECK(load->errors()[0] == "could not load res://bad.txt: the text is broken");
    CHECK(load->errors()[1] == "could not load res://missing.txt: file not found");
    CHECK(project.log->count(beagle::Severity::Error) == 2);
    CHECK(assets->load<Text>("res://good.txt")->text == "good");
}

TEST_CASE("a cancelled load stops, and leaves alone what something else is loading") {
    Project project;
    project.write("a.txt", "a");
    project.write("b.txt", "b");
    const auto assets = project.open();
    const std::vector<std::string> both{"res://a.txt", "res://b.txt"};
    const std::vector<std::string> one{"res://b.txt"};
    const auto first = assets->loadAsync(both);
    const auto second = assets->loadAsync(one);

    first->cancel();
    finish(*assets, *second);

    CHECK_FALSE(first->isReady());
    CHECK(project.loader->decodes == 1);
    CHECK(assets->loadedCount() == 1);
}

TEST_CASE("the result of a load keeps its assets, and nothing else does") {
    Project project;
    project.write("a.txt", "a");
    const auto assets = project.open();
    const std::vector<std::string> paths{"res://a.txt"};
    auto load = assets->loadAsync(paths);
    finish(*assets, *load);
    assets->collect();
    CHECK(assets->loadedCount() == 1);
    load.reset();
    assets->collect();
    CHECK(assets->loadedCount() == 0);

    // A load that nobody waits for goes on.
    assets->loadAsync(paths);
    for (int i = 0; i < 5; ++i) {
        assets->updateLoading();
    }
    CHECK(assets->loadedCount() == 1);
}

TEST_CASE("each frame finishes at least one asset, and no more once its time is up") {
    Project project;
    std::vector<std::string> paths;
    for (int i = 0; i < 5; ++i) {
        project.write(std::format("{}.txt", i), "text");
        paths.push_back(std::format("res://{}.txt", i));
    }
    const auto assets = project.open();
    const auto load = assets->loadAsync(paths);
    std::vector<std::size_t> counts;
    for (int i = 0; i < 20 && !load->isReady(); ++i) {
        assets->updateLoading({.seconds = 0.0});
        counts.push_back(assets->loadedCount());
    }
    REQUIRE(load->isReady());
    REQUIRE(counts.size() >= 5);
    CHECK(std::vector(counts.end() - 5, counts.end()) == std::vector<std::size_t>{1, 2, 3, 4, 5});
}

TEST_CASE("assets that need each other in a circle are reported in the background too") {
    Project project;
    project.write("a.txt", "include res://b.txt");
    project.write("b.txt", "include res://a.txt");
    const auto assets = project.open();
    const std::vector<std::string> paths{"res://a.txt"};
    const auto load = assets->loadAsync(paths);
    finish(*assets, *load);
    CHECK(project.log->contains("circle"));
}

TEST_CASE("what an asset only mentions is loaded if the asset itself was asked for") {
    Project project;
    project.write("level1.txt", "mention res://level2.txt");
    project.write("level2.txt", "mention res://level3.txt");
    project.write("level3.txt", "the end");
    const auto assets = project.open();
    const std::vector<std::string> first{"res://level1.txt"};
    const std::vector<std::string> second{"res://level2.txt"};

    const auto load = assets->loadAsync(first);
    finish(*assets, *load);
    CHECK(assets->loadedCount() == 2);

    // It is loaded already, but not what it mentions.
    const auto next = assets->loadAsync(second);
    finish(*assets, *next);
    CHECK(assets->loadedCount() == 3);
}

TEST_CASE("a file that changes while it is loading is read again") {
    Project project;
    project.write("a.txt", "old");
    project.write("b.txt", "gone");
    const auto assets = project.open();
    const std::vector<std::string> paths{"res://a.txt", "res://b.txt"};
    const auto load = assets->loadAsync(paths);
    assets->updateLoading({.seconds = 0.0});
    project.write("a.txt", "new text");
    std::filesystem::remove(project.file("b.txt"));
    std::filesystem::remove(project.file("b.txt.meta"));

    assets->refresh();
    finish(*assets, *load);

    CHECK(assets->load<Text>("res://a.txt")->text == "new text");
    CHECK(load->errors() == std::vector<std::string>{"could not load res://b.txt: the file was removed while it was loading"});
}
