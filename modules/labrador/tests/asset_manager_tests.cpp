#include <chrono>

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

namespace {

struct Number {
    static constexpr const char* assetTypeName = "Number";
    using Decoded = int;
};
class NumberLoader final : public AssetLoader<Number> {
public:
    Result<int> decode(std::span<const std::byte>, const collie::Value&) override { return 1; }
    Result<std::unique_ptr<Number>> finalize(int, LoadContext&) override { return std::make_unique<Number>(); }
};

}  // namespace

TEST_CASE("an asset of another type is refused") {
    Project project;
    project.write("a.txt", "a");
    const auto assets = project.manager();
    assets->addLoader<Number>("number", {".number"}, std::make_unique<NumberLoader>());
    REQUIRE(assets->openIndex(IndexSource::Scan).ok());
    CHECK_FALSE(assets->load<Number>("res://a.txt"));
    CHECK(project.log->contains("it is an asset of type Text, but the type Number is needed"));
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

// --- Changes on disk ---

using Paths = std::vector<std::string>;

TEST_CASE("a changed file is loaded once it stays the same between two checks") {
    Project project;
    project.write("a.txt", "one");
    project.write("other.txt", "other");
    const auto assets = project.open();
    const auto text = assets->load<Text>("res://a.txt");
    const std::uint32_t version = text.version();
    CHECK(assets->update().empty());

    project.write("a.txt", "one and a half");
    CHECK(assets->update().empty());
    project.write("a.txt", "the second version");
    CHECK(assets->update().empty());
    CHECK(text->text == "one");
    CHECK(assets->update().loaded == Paths{"res://a.txt"});
    CHECK(text->text == "the second version");
    CHECK(text.version() != version);
    CHECK(assets->update().empty());
}

TEST_CASE("a folder can be read on another thread, and what is read before a refresh is not used") {
    Project project;
    project.write("a.txt", "one");
    const auto assets = project.open();
    const auto text = assets->load<Text>("res://a.txt");
    CHECK_FALSE(assets->finishUpdate(true));
    project.write("a.txt", "the second version");
    for (int i = 0; i < 2; ++i) {
        CHECK(text->text == "one");
        assets->startUpdate();
        assets->startUpdate();
        REQUIRE(assets->finishUpdate(true));
    }
    CHECK(text->text == "the second version");

    assets->startUpdate();
    std::filesystem::remove(project.file("a.txt"));
    assets->refresh();
    CHECK(assets->finishUpdate(true)->empty());
    CHECK_FALSE(text);
}

TEST_CASE("the old version of an asset stays if the new one does not load") {
    Project project;
    project.write("a.txt", "good");
    const auto assets = project.open();
    const auto text = assets->load<Text>("res://a.txt");

    project.write("a.txt", "broken");
    CHECK(assets->refresh().loaded.empty());
    CHECK(text->text == "good");
    CHECK(text.slot()->isLoaded());
    CHECK(project.log->contains("could not load the new version of res://a.txt: the text is broken. The old one is"));

    project.write("a.txt", "good again");
    CHECK(assets->refresh().loaded == Paths{"res://a.txt"});
    CHECK(text->text == "good again");
}

TEST_CASE("a new file gets a .meta file and joins the index") {
    Project project;
    const auto assets = project.manager();
    project.write("first.txt", "first");
    REQUIRE(assets->openIndex(IndexSource::Scan).ok());
    project.write("later.txt", "later");
    CHECK(assets->update().empty());
    CHECK_FALSE(project.files.isFile(project.file("later.txt.meta")));
    CHECK(assets->update().added == Paths{"res://later.txt"});
    CHECK(project.files.isFile(project.file("later.txt.meta")));
    CHECK(assets->load<Text>("res://later.txt")->text == "later");
    CHECK(assets->update().empty());
    CHECK(assets->update().empty());
    // A game that is started now knows it too.
    CHECK(project.open(IndexSource::Saved)->index().find("res://later.txt"));
}

TEST_CASE("references follow a file that is moved together with its .meta file") {
    Project project;
    project.write("old.txt", "content");
    project.write("parent.txt", "include res://old.txt");
    const auto assets = project.open();
    const auto text = assets->load<Text>("res://old.txt");
    std::filesystem::create_directories(project.file("sub"));
    std::filesystem::rename(project.file("old.txt"), project.file("sub/new.txt"));
    std::filesystem::rename(project.file("old.txt.meta"), project.file("sub/new.txt.meta"));

    CHECK(assets->update().empty());
    const FileChanges changes = assets->update();
    REQUIRE(changes.moved.size() == 1);
    CHECK(changes.moved.front() == std::pair<std::string, std::string>("res://old.txt", "res://sub/new.txt"));
    CHECK(changes.removed.empty());
    CHECK(changes.added.empty());
    CHECK(text.path() == "res://sub/new.txt");
    CHECK(text->text == "content");
    CHECK(assets->load<Text>("res://sub/new.txt").slot() == text.slot());

    project.write("sub/new.txt", "newer content");
    assets->refresh();
    CHECK(text->text == "newer content");
}

TEST_CASE("no .meta file is made for a file that is already gone") {
    Project project;
    const auto assets = project.manager();
    REQUIRE(project.files.createFolder(project.folder()).ok());
    REQUIRE(assets->openIndex(IndexSource::Scan).ok());
    project.write("short.txt", "short");
    assets->update();
    std::filesystem::remove(project.file("short.txt"));
    assets->update();
    assets->update();
    CHECK_FALSE(project.files.isFile(project.file("short.txt.meta")));
    CHECK(assets->update().empty());
}

TEST_CASE("two files that swap names keep their references") {
    Project project;
    project.write("a.txt", "A");
    project.write("b.txt", "B");
    const auto assets = project.open();
    // Files that are made together can have the same time. The .meta files then look the same from outside.
    const auto time = std::filesystem::last_write_time(project.file("a.txt"));
    std::filesystem::last_write_time(project.file("b.txt"), time + std::chrono::seconds(1));
    for (const char* meta : {"a.txt.meta", "b.txt.meta"}) {
        std::filesystem::last_write_time(project.file(meta), time);
    }
    assets->refresh();
    const auto a = assets->load<Text>("res://a.txt");
    const auto b = assets->load<Text>("res://b.txt");
    for (const char* extension : {".txt", ".txt.meta"}) {
        const auto file = [&](const char* name) { return project.file(name + std::string(extension)); };
        std::filesystem::rename(file("a"), file("c"));
        std::filesystem::rename(file("b"), file("a"));
        std::filesystem::rename(file("c"), file("b"));
    }
    CHECK(assets->refresh().moved.size() == 2);
    CHECK(a.path() == "res://b.txt");
    CHECK(a->text == "A");
    CHECK(b.path() == "res://a.txt");
    CHECK(assets->load<Text>("res://a.txt")->text == "B");
}

TEST_CASE("a reference to a deleted file is empty until the file returns") {
    Project project;
    project.write("a.txt", "a");
    const auto assets = project.open();
    const auto text = assets->load<Text>("res://a.txt");
    std::filesystem::remove(project.file("a.txt"));

    CHECK(assets->update().empty());
    CHECK(assets->update().removed == Paths{"res://a.txt"});
    CHECK_FALSE(text);
    CHECK(text.path() == "res://a.txt");
    CHECK(project.log->contains("res://a.txt.meta belongs to a file that is gone. It is kept"));
    CHECK(project.files.isFile(project.file("a.txt.meta")));

    project.write("a.txt", "back");
    CHECK(assets->update().empty());
    CHECK(assets->update().loaded == Paths{"res://a.txt"});
    CHECK(text->text == "back");
}

TEST_CASE("a reference that was made before its file existed finds it later") {
    Project project;
    project.write("parent.txt", "include res://later.txt");
    const auto assets = project.open();
    const auto parent = assets->load<Text>("res://parent.txt");
    const auto early = assets->load<Text>("res://later.txt");
    CHECK_FALSE(early);
    project.write("later.txt", "here now");
    CHECK(assets->refresh().loaded == Paths{"res://later.txt", "res://parent.txt"});
    CHECK(early->text == "here now");
    CHECK(parent->includes.at(0)->text == "here now");
    CHECK(early.slot()->id());
}

TEST_CASE("an asset is loaded again when one that it depends on changes") {
    Project project;
    project.write("a.txt", "include res://b.txt");
    project.write("b.txt", "include res://c.txt");
    project.write("c.txt", "c");
    const auto assets = project.open();
    const auto a = assets->load<Text>("res://a.txt");
    const int decodes = project.loader->decodes;
    project.write("c.txt", "changed");
    CHECK(assets->refresh().loaded == Paths{"res://a.txt", "res://b.txt", "res://c.txt"});
    CHECK(project.loader->decodes == decodes + 3);
    CHECK(a->includes.at(0)->includes.at(0)->text == "changed");
}

TEST_CASE("changed settings are saved beside the asset and applied at once") {
    Project project;
    project.write("a.txt", "a");
    const auto assets = project.open();
    const auto text = assets->load<Text>("res://a.txt");
    const Id128 id = text.slot()->id();
    collie::Object settings;
    settings.set("suffix", "!");
    REQUIRE(assets->writeSettings("res://a.txt", settings).ok());
    CHECK(text->text == "a!");
    CHECK(assets->update().empty());
    CHECK_FALSE(assets->writeSettings("res://missing.txt", settings).ok());

    const auto later = project.open();
    CHECK(later->load<Text>("res://a.txt")->text == "a!");
    CHECK(later->index().find(id)->path == "res://a.txt");
}

TEST_CASE("a problem with a file is logged once, not in every check") {
    Project project;
    project.write("a.txt", "a");
    project.write("a.txt.meta", "{ nonsense");
    const auto assets = project.open();
    CHECK(project.log->errorCount() == 1);
    for (int i = 0; i < 3; ++i) {
        project.write("b.txt", std::string(static_cast<std::size_t>(i + 1), 'b'));
        assets->refresh();
    }
    CHECK(project.log->errorCount() == 1);
}

TEST_CASE("files are not watched with a saved index") {
    Project project;
    project.write("a.txt", "a");
    project.open();
    const auto assets = project.open(IndexSource::Saved);
    const auto text = assets->load<Text>("res://a.txt");
    project.write("a.txt", "changed");
    assets->update();
    CHECK(assets->update().empty());
    CHECK(text->text == "a");
}

TEST_CASE("the use of assets lists their memory, their references, and the assets that need them") {
    Project project;
    project.write("a.txt", "include res://b.txt");
    project.write("b.txt", "four");
    const auto assets = project.open();
    const auto a = assets->load<Text>("res://a.txt");
    const auto b = assets->load<Text>("res://b.txt");

    const std::vector<AssetUse> usage = assets->usage();

    REQUIRE(usage.size() == 2);
    CHECK(usage[1].path == "res://b.txt");
    CHECK(usage[1].type == "Text");
    CHECK(usage[1].memory.main == 4);
    CHECK(usage[1].neededBy == std::vector<std::string>{"res://a.txt"});
    // Of the variable above, of the asset, and of what it depends on.
    CHECK(usage[1].references == 3);
    CHECK(usage[0].references == 1);
    CHECK(assets->failures().empty());
}

TEST_CASE("assets that did not load are listed with the reason until they load") {
    Project project;
    project.write("bad.txt", "broken");
    const auto assets = project.open();
    const auto bad = assets->load<Text>("res://bad.txt", "a test");
    const auto missing = assets->load<Text>("res://missing.txt");

    const std::vector<AssetFailure> failures = assets->failures();
    REQUIRE(failures.size() == 2);
    CHECK(failures[0].path == "res://bad.txt");
    CHECK(failures[0].reason == "the text is broken");
    CHECK(failures[0].requester == "a test");
    CHECK(failures[1].reason == "file not found");
    CHECK(assets->usage().empty());

    project.write("bad.txt", "repaired");
    project.write("missing.txt", "found");
    assets->refresh();
    CHECK(assets->failures().empty());
    CHECK(assets->usage().size() == 2);

    project.write("bad.txt", "broken");
    assets->refresh();
    // The old version is still used.
    REQUIRE(assets->failures().size() == 1);
    CHECK(assets->usage().size() == 2);
    std::filesystem::remove(project.file("bad.txt"));
    assets->refresh();
    REQUIRE(assets->failures().size() == 1);
    CHECK(assets->failures()[0].reason == "the file was removed");
}
