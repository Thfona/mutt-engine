#include <array>
#include <filesystem>
#include <format>
#include <system_error>
#include <thread>

#include "mutt/newfoundland/thread.h"
#include "project_fixture.h"

using namespace mutt;
using namespace mutt::labrador;
using namespace mutt::labrador::test;

TEST_CASE("a scan creates missing .meta files and keeps existing ones") {
    Project project;
    project.write("a.txt", "a");
    project.write("sub/b.txt", "b");
    project.write("notes.md", "not an asset");
    project.write(".git/c.txt", "hidden");

    const Id128 id = project.open()->index().find("res://a.txt")->id;
    CHECK(id);
    const auto assets = project.open();
    CHECK(assets->index().entries().size() == 2);
    CHECK(assets->index().find("res://a.txt")->id == id);
    CHECK(assets->index().find(id)->path == "res://a.txt");
    CHECK_FALSE(project.files.isFile(project.file("notes.md.meta")));
}

TEST_CASE("programs that open a project at the same time agree on the IDs") {
    Project project;
    for (int i = 0; i < 40; ++i) {
        project.write(std::format("{}.txt", i), "text");
    }
    std::array<AssetIndex, 3> indices;
    {
        std::vector<std::thread> programs;
        for (AssetIndex& index : indices) {
            programs.emplace_back([&] {
                const newfoundland::ThreadCleanup cleanup;
                auto listing = ProjectListing::read(project.files, project.file(""));
                if (listing) {
                    index = AssetIndex::build(project.files, project.file(""), *listing,
                                              [](std::string_view extension) { return extension == ".txt" ? "text" : ""; });
                }
            });
        }
        for (std::thread& program : programs) {
            program.join();
        }
    }
    CHECK(indices[0].entries().size() == 40);
    CHECK(indices[0].entries() == indices[1].entries());
    CHECK(indices[0].entries() == indices[2].entries());
}

TEST_CASE("a project can be viewed without writing to its folder") {
    Project project;
    project.write("a.txt", "a");

    const auto assets = project.open(IndexSource::View);
    const Id128 id = assets->index().find("res://a.txt")->id;
    CHECK(id);
    CHECK(assets->load<Text>("res://a.txt")->text == "a");
    project.write("b.txt", "b");
    CHECK(assets->refresh().added == std::vector<std::string>{"res://b.txt"});
    CHECK(assets->index().find("res://a.txt")->id == id);
    CHECK_FALSE(project.files.isFile(project.file("a.txt.meta")));
    CHECK_FALSE(project.files.isFile(project.file(".mutt-cache/assets.index")));

    // A .meta file that another program makes counts from then on.
    const Id128 other = project.open()->index().find("res://a.txt")->id;
    assets->refresh();
    CHECK(assets->index().find("res://a.txt")->id == other);
}

TEST_CASE("no .meta files are created behind links that lead out of the project, if that is not wanted") {
    Project project;
    project.write("a.txt", "a");
    REQUIRE(project.files.createFolder(project.folder("other")).ok());
    REQUIRE(project.files.writeAtomic(project.folder("other") + "/b.txt", std::string_view("b")).ok());
    std::error_code failed;
    std::filesystem::create_directory_symlink(project.folder("other"), project.file("link"), failed);
    if (failed) {
        SKIP("this user may not create links");
    }

    const auto assets = project.open(IndexSource::Inside);

    const Id128 id = assets->index().find("res://link/b.txt")->id;
    CHECK(id);
    CHECK(project.files.isFile(project.file("a.txt.meta")));
    CHECK_FALSE(project.files.isFile(project.file("link/b.txt.meta")));
    CHECK(assets->load<Text>("res://link/b.txt")->text == "b");
    CHECK(assets->refresh().empty());
    CHECK(assets->index().find("res://link/b.txt")->id == id);
}

TEST_CASE("the saved index is the same for the same project, and lists assets by path") {
    Project project;
    project.write("b.txt", "b");
    project.write("a.txt", "a");
    project.open();
    const std::string first = project.files.readText(project.file(".mutt-cache/assets.index")).value();
    project.open();
    CHECK(project.files.readText(project.file(".mutt-cache/assets.index")).value() == first);
    CHECK(first.find("res://a.txt") < first.find("res://b.txt"));
}

TEST_CASE("a project runs from its saved index, and fails clearly without one") {
    Project project;
    project.write("a.txt", "a");
    const auto result = project.manager()->openIndex(IndexSource::Saved);
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().message().find("--build-index") != std::string::npos);

    project.open();
    project.write("later.txt", "not in the index");
    const auto assets = project.open(IndexSource::Saved);
    CHECK(assets->load<Text>("res://a.txt")->text == "a");
    CHECK_FALSE(assets->index().find("res://later.txt"));
}

TEST_CASE("two assets with one ID are reported, and the first path keeps it") {
    Project project;
    project.write("b.txt", "b");
    project.open();
    const std::string meta = project.files.readText(project.file("b.txt.meta")).value();
    project.write("a.txt", "a");
    project.write("a.txt.meta", meta);

    const auto assets = project.open();
    CHECK(project.log->contains("res://a.txt and res://b.txt have the same ID"));
    CHECK(assets->index().find("res://a.txt")->id);
    CHECK_FALSE(assets->index().find("res://b.txt")->id);
    CHECK(assets->load<Text>("res://b.txt")->text == "b");
}

TEST_CASE("an invalid .meta file is reported and not overwritten") {
    Project project;
    project.write("a.txt", "a");
    project.write("a.txt.meta", "{ nonsense");
    const auto assets = project.open();
    CHECK(project.log->contains("res://a.txt is left out"));
    CHECK(project.files.readText(project.file("a.txt.meta")).value() == "{ nonsense");
}

TEST_CASE("paths cannot leave their root") {
    CHECK(parseVirtualPath("res://sprites/hero.png").value().relative == "sprites/hero.png");
    CHECK(parseVirtualPath("user://a.txt").value().root == Root::User);
    for (const char* path : {"res://../secret", "res://a/../../b", "res://", "res:///a", "res://a//b", "res://a\\b",
                             "res://C:/a", "res://./a", "hero.png", "http://x/y", "/etc/passwd", "res://a/"}) {
        CAPTURE(path);
        CHECK_FALSE(parseVirtualPath(path).ok());
    }
    CHECK(extensionOf("res://a.b/Hero.PNG") == ".png");
    CHECK(extensionOf("res://a.b/hero").empty());
}
