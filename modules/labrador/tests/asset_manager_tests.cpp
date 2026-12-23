#include "mutt/labrador/font.h"
#include "project_fixture.h"

using namespace mutt;
using namespace mutt::labrador;
using namespace mutt::labrador::test;

TEST_CASE("the same asset requested twice is loaded once") {
    Project project;
    project.write("a.txt", "a");
    const auto assets = project.open();
    const auto first = assets->load<Text>("res://a.txt");
    const auto second = assets->load<Text>("res://a.txt");
    CHECK(first.get() == second.get());
    CHECK(project.loader->decodes == 1);
}

TEST_CASE("an asset without references is unloaded, and its handle reports invalid") {
    Project project;
    project.write("a.txt", "include res://b.txt");
    project.write("b.txt", "b");
    const auto assets = project.open();
    auto reference = assets->load<Text>("res://a.txt");
    const AssetHandle<Text> handle = assets->handle(reference);
    CHECK(reference->includes.at(0)->text == "b");
    CHECK(assets->loadedCount() == 2);

    assets->collect();
    CHECK(assets->get(handle) == reference.get());
    CHECK(assets->loadedCount() == 2);

    reference = {};
    CHECK(assets->get(handle) != nullptr);
    assets->collect();
    CHECK(assets->get(handle) == nullptr);
    CHECK(assets->loadedCount() == 0);
}

TEST_CASE("a failed load names the asset, the reason, and what requested it") {
    Project project;
    project.write("bad.txt", "broken");
    project.write("parent.txt", "include res://missing.txt");
    const auto assets = project.open();

    CHECK_FALSE(assets->load<Text>("res://bad.txt", "Label on \"Player\""));
    CHECK(project.log->contains(
        "could not load res://bad.txt: the text is broken (requested by Label on \"Player\")"));

    const auto parent = assets->load<Text>("res://parent.txt");
    CHECK(parent);
    CHECK(project.log->contains("could not load res://missing.txt: file not found (requested by res://parent.txt)"));
    // The reference still knows what it refers to, so that saving a scene does not lose it.
    CHECK(parent->includes.at(0).path() == "res://missing.txt");
}

TEST_CASE("a path with the wrong case is refused on every platform") {
    Project project;
    project.write("Hero.txt", "hero");
    const auto assets = project.open();
    CHECK_FALSE(assets->load<Text>("res://hero.txt"));
    CHECK(project.log->contains("The file is called res://Hero.txt"));
}

TEST_CASE("assets that depend on each other in a circle are an error") {
    Project project;
    project.write("a.txt", "include res://b.txt");
    project.write("b.txt", "include res://a.txt");
    const auto assets = project.open();
    assets->load<Text>("res://a.txt");
    CHECK(project.log->contains("circle"));
    assets->collect();
    CHECK(assets->loadedCount() == 0);
}

TEST_CASE("renaming an asset with its .meta file keeps references working") {
    Project project;
    project.write("old.txt", "content");
    const Id128 id = project.open()->index().find("res://old.txt")->id;
    std::filesystem::rename(project.file("old.txt"), project.file("new.txt"));
    std::filesystem::rename(project.file("old.txt.meta"), project.file("new.txt.meta"));

    const auto assets = project.open();
    const auto reference = assets->load<Text>(collie::AssetReference{id, "res://old.txt"});
    REQUIRE(reference);
    CHECK(reference->text == "content");
    CHECK(reference.path() == "res://new.txt");
    CHECK(project.log->errorCount() == 0);
}

TEST_CASE("a project copied to another folder loads unchanged") {
    Project project;
    project.write("a.txt", "a");
    const Id128 id = project.open()->index().find("res://a.txt")->id;
    std::filesystem::copy(project.folder(), project.folder("copy"), std::filesystem::copy_options::recursive);
    const auto assets = project.open(IndexSource::Scan, "copy");
    CHECK(assets->load<Text>(collie::AssetReference{id, ""})->text == "a");
}

TEST_CASE("a changed file and changed settings are used the next time the game runs") {
    Project project;
    project.write("a.txt", "one");
    CHECK(project.open()->load<Text>("res://a.txt")->text == "one");
    std::string meta = project.files.readText(project.file("a.txt.meta")).value();
    meta.replace(meta.find("{}"), 2, "{ \"suffix\": \"!\" }");
    project.write("a.txt", "two");
    project.write("a.txt.meta", meta);
    CHECK(project.open()->load<Text>("res://a.txt")->text == "two!");
}

TEST_CASE("two loaders for one extension are an error") {
    Project project;
    const auto assets = project.manager();
    CHECK(assets->checkLoaders().ok());
    assets->addLoader<Text>("other", {".txt"}, std::make_unique<TextLoader>());
    CHECK_FALSE(assets->checkLoaders().ok());
}

TEST_CASE("an asset of another type is refused") {
    Project project;
    project.write("a.txt", "a");
    const auto assets = project.manager();
    registerLoaders(*assets);
    REQUIRE(assets->openIndex(IndexSource::Scan).ok());
    CHECK_FALSE(assets->load<Font>("res://a.txt"));
    CHECK(project.log->contains("it is an asset of type Text, but the type Font is needed"));
}

TEST_CASE("files built into the engine can be loaded, and games can write only to user://") {
    Project project;
    project.write("a.txt", "a");
    const auto assets = project.open();
    const std::string text = "built in";
    assets->addBuiltIn("note.txt", std::as_bytes(std::span(text.data(), text.size())));
    CHECK(assets->load<Text>("engine://note.txt")->text == "built in");
    CHECK_FALSE(assets->load<Text>("engine://other.txt"));

    CHECK_FALSE(assets->writeUserFile("res://a.txt", "x").ok());
    REQUIRE(assets->writeUserFile("user://logs/a.txt", "x").ok());
    CHECK(assets->readText("user://logs/a.txt").value() == "x");
}

TEST_CASE("a font is checked when it is loaded") {
    Project project;
    // A header with one empty table.
    std::string font("\x00\x01\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00", 12);
    font += std::string("headxxxx\x00\x00\x00\x1C\x00\x00\x00\x00", 16);
    project.write("good.ttf", font);
    project.write("short.ttf", font.substr(0, 20));
    project.write("text.ttf", "this is not a font at all");
    const auto assets = project.manager();
    registerLoaders(*assets);
    REQUIRE(assets->openIndex(IndexSource::Scan).ok());
    CHECK(assets->load<Font>("res://good.ttf"));
    CHECK_FALSE(assets->load<Font>("res://short.ttf"));
    CHECK_FALSE(assets->load<Font>("res://text.ttf"));
}
