#include "mutt/labrador/archive.h"

#include <algorithm>
#include <memory>

#include "project_fixture.h"

using namespace mutt;
using namespace mutt::labrador;
using namespace mutt::labrador::test;

namespace {

struct PackedProject : Project {
    std::string pack = file("game.pack");

    PackedProject() {
        write("a.txt", "include res://sub/b.txt");
        write("sub/b.txt", "bee");
        write("empty.txt", "");
        const auto assets = open();
        std::vector<ArchiveSource> sources;
        for (const char* name : {"a.txt", "sub/b.txt", "empty.txt"}) {
            sources.push_back({name, file(name)});
        }
        sources.push_back({"notes/made.md", "", "from memory"});
        REQUIRE(writeArchive(files, pack, sources, assets->index()).ok());
    }
    std::string damaged(const std::function<void(std::vector<std::byte>&)>& change) const {
        std::vector<std::byte> bytes = files.read(pack).value();
        change(bytes);
        REQUIRE(files.writeAtomic(file("bad.pack"), bytes).ok());
        const auto opened = Archive::open(files, file("bad.pack"));
        REQUIRE_FALSE(opened.ok());
        return opened.error().text();
    }
};

}  // namespace

TEST_CASE("an archive returns the bytes of its files, and says which are missing") {
    PackedProject project;
    const auto archive = Archive::open(project.files, project.pack);
    REQUIRE(archive.ok());
    CHECK(archive->readText("sub/b.txt").value() == "bee");
    CHECK(archive->readText("empty.txt").value().empty());
    CHECK(archive->readText("notes/made.md").value() == "from memory");
    CHECK(archive->sizeOf("sub/b.txt").value() == 3);
    CHECK(archive->read("other.txt").error().code() == ErrorCode::NotFound);
}

TEST_CASE("assets load from an archive without the project folder") {
    PackedProject project;
    const std::string pack = project.root.generic_string() + "/moved.pack";
    REQUIRE(project.files.move(project.pack, pack).ok());
    REQUIRE(project.files.removeAll(project.folder()).ok());
    AssetFolders folders{"", project.folder("user")};
    folders.archive = std::make_shared<const Archive>(Archive::open(project.files, pack).value());
    AssetManager assets(project.files, folders);
    assets.addLoader<Text>("text", {".txt"}, std::make_unique<TextLoader>());

    REQUIRE(assets.openIndex(IndexSource::Scan).ok());

    const auto text = assets.load<Text>("res://a.txt");
    REQUIRE(text);
    CHECK(text->includes.front()->text == "bee");
    const std::string paths[] = {"res://sub/b.txt"};
    const auto load = assets.loadAsync(paths);
    while (!load->isReady()) {
        assets.updateLoading();
    }
    CHECK(load->errors().empty());
    CHECK(assets.readText("res://notes/made.md").value() == "from memory");
}

TEST_CASE("a damaged or shortened archive gives an error") {
    PackedProject project;
    CHECK(project.damaged([](auto& bytes) { bytes.resize(10); }).find("too short") != std::string::npos);
    CHECK(project.damaged([](auto& bytes) { bytes.resize(bytes.size() - 5); }).find("incomplete") != std::string::npos);
    CHECK(project.damaged([](auto& bytes) { bytes[0] = std::byte{'X'}; }).find("not an archive") != std::string::npos);
    CHECK(project.damaged([](auto& bytes) { bytes[8] = std::byte{9}; }).find("version 9") != std::string::npos);
    CHECK(project.damaged([](auto& bytes) { std::fill(bytes.begin() + 16, bytes.begin() + 32, std::byte{0xff}); })
              .find("incomplete") != std::string::npos);
    CHECK(project.damaged([](auto& bytes) { bytes.back() = bytes[bytes.size() - 2] = std::byte{'x'}; })
              .find("bad.pack") != std::string::npos);
    CHECK(Archive::open(project.files, project.file("none.pack")).error().code() == ErrorCode::NotFound);
}

TEST_CASE("positions outside of an archive are refused") {
    PackedProject project;
    const std::string message = project.damaged([](auto& bytes) {
        const std::string wanted = "\"size\"";
        const auto found = std::search(bytes.begin(), bytes.end(), wanted.begin(), wanted.end(),
                                       [](std::byte a, char b) { return a == static_cast<std::byte>(b); });
        REQUIRE(found != bytes.end());
        auto digit = std::find_if(found, bytes.end(), [](std::byte b) { return b >= std::byte{'0'} && b <= std::byte{'9'}; });
        // The text keeps its length, because there is room for one more digit after the colon.
        *(digit - 1) = std::byte{'9'};
        *digit = std::byte{'9'};
    });
    CHECK(message.find("outside") != std::string::npos);
}

TEST_CASE("writing an archive can be cancelled, and leaves no file") {
    PackedProject project;
    const std::string path = project.file("half.pack");
    const auto result = writeArchive(project.files, path, {{"a.txt", project.file("a.txt")}, {"b", "", "b"}}, {},
                                     [](std::size_t file) { return file < 1; });
    CHECK_FALSE(result.ok());
    CHECK_FALSE(project.files.isFile(path));
}
