#include <SDL3/SDL.h>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>

#include "mutt/basenji/id.h"
#include "mutt/newfoundland/file_system.h"
#include "mutt/newfoundland/process.h"
#include "mutt/newfoundland/thread.h"

using namespace mutt;
using namespace mutt::newfoundland;

namespace {

struct FolderFixture {
    FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-files-" + Id64::random().toString());
    FolderFixture() { std::filesystem::create_directories(root); }
    ~FolderFixture() {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    std::string path(const std::string& name) const { return joinPath(root.generic_string(), name); }
};

bool isWhole(const std::string& text) {
    return text == std::string(200'000, 'a') || text == std::string(300'000, 'b');
}

}  // namespace

TEST_CASE_METHOD(FolderFixture, "a written file is read back unchanged and leaves nothing else behind") {
    const std::string text("line one\r\nline two\0end", 22);
    REQUIRE(files.writeAtomic(path("a.txt"), text));
    REQUIRE(files.writeAtomic(path("a.txt"), text));
    CHECK(files.readText(path("a.txt")).value() == text);
    CHECK(files.list(root.generic_string()).value().size() == 1);
}

TEST_CASE_METHOD(FolderFixture, "reading a missing file reports that it was not found") {
    const auto result = files.read(path("missing.txt"));
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().code() == ErrorCode::NotFound);
}

TEST_CASE_METHOD(FolderFixture, "removing what does not exist is no error") {
    CHECK(files.remove(path("missing.txt")).ok());
    CHECK(files.remove(path("missing/a.txt")).ok());
    CHECK(files.removeAll(path("missing/a")).ok());
}

TEST_CASE_METHOD(FolderFixture, "writing into a missing folder is an error") {
    CHECK_FALSE(files.writeAtomic(path("missing/a.txt"), "text").ok());
}

TEST_CASE_METHOD(FolderFixture, "file names with non-Latin characters work") {
    const std::string name = "\xE7\x8A\xAC-\xD1\x81\xD0\xBE\xD0\xB1\xD0\xB0\xD0\xBA\xD0\xB0-\xC3\xA7\xC3\xA3o.txt";
    REQUIRE(files.writeAtomic(path(name), "woof"));
    CHECK(files.readText(path(name)).value() == "woof");
    CHECK(files.list(root.generic_string()).value().at(0).name == name);
}

TEST_CASE_METHOD(FolderFixture, "folders are listed by name with sizes") {
    REQUIRE(files.createFolder(path("b/c")));
    REQUIRE(files.writeAtomic(path("a.txt"), "12345"));
    const auto entries = files.list(root.generic_string()).value();
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].name == "a.txt");
    CHECK(entries[0].size == 5);
    CHECK_FALSE(entries[0].isFolder);
    CHECK(entries[1].name == "b");
    CHECK(entries[1].isFolder);
    CHECK_FALSE(files.list(path("missing")).ok());
}

TEST_CASE_METHOD(FolderFixture, "killing a process during an atomic write leaves a valid file") {
    const std::string target = path("save.dat");
    REQUIRE(files.writeAtomic(target, std::string(200'000, 'a')));
    const char* arguments[] = {MUTT_ATOMIC_WRITER, target.c_str(), nullptr};
    for (int attempt = 0; attempt < 12; ++attempt) {
        SDL_Process* process = SDL_CreateProcess(arguments, false);
        REQUIRE(process);
        SDL_DelayNS(SDL_MS_TO_NS(20) + SDL_US_TO_NS(1300) * static_cast<Uint64>(attempt));
        SDL_KillProcess(process, true);
        int code = 0;
        SDL_WaitProcess(process, true, &code);
        SDL_DestroyProcess(process);
        REQUIRE(isWhole(files.readText(target).value()));
    }
}

TEST_CASE_METHOD(FolderFixture, "a path is inside a folder only if no link leads out of it") {
    REQUIRE(files.createFolder(path("in/deep")).ok());
    REQUIRE(files.createFolder(path("inner")).ok());
    CHECK(files.isInside(path("in"), path("in")));
    CHECK(files.isInside(path("in/deep/missing/file.txt"), path("in")));
    CHECK_FALSE(files.isInside(path("inner"), path("in")));
    CHECK_FALSE(files.isInside(path("in/../inner"), path("in")));
    std::error_code failed;
    std::filesystem::create_directory_symlink(path("inner"), path("in/link"), failed);
    if (failed) {
        SKIP("this user may not create links");
    }
    CHECK_FALSE(files.isInside(path("in/link/missing.txt"), path("in")));
}

TEST_CASE("joining paths uses exactly one slash") {
    CHECK(joinPath("a/", "/b") == "a/b");
    CHECK(joinPath("a", "b/c") == "a/b/c");
}

TEST_CASE_METHOD(FolderFixture, "the stamp of a file differs after it was changed") {
    CHECK_FALSE(files.stamp(path("a.txt")));
    REQUIRE(files.writeAtomic(path("a.txt"), std::string_view("one")).ok());
    const auto before = files.stamp(path("a.txt"));
    REQUIRE(before);
    CHECK(files.stamp(path("a.txt")) == before);
    REQUIRE(files.writeAtomic(path("a.txt"), std::string_view("three")).ok());
    CHECK(files.stamp(path("a.txt")) != before);
}

TEST_CASE_METHOD(FolderFixture, "a new version of a file has a later time, whatever the clock says") {
    REQUIRE(files.writeAtomic(path("a.txt"), std::string_view("one")).ok());
    // As if the clock stood still, or had been set back.
    const auto ahead = std::filesystem::file_time_type::clock::now() + std::chrono::hours(1);
    std::filesystem::last_write_time(root / "a.txt", ahead);
    for (const char* text : {"two", "six"}) {
        const auto before = files.stamp(path("a.txt"));
        REQUIRE(files.writeAtomic(path("a.txt"), std::string_view(text)).ok());
        const auto after = files.stamp(path("a.txt"));
        REQUIRE(before);
        REQUIRE(after);
        CHECK(after->modifiedNs > before->modifiedNs);
    }
}

TEST_CASE_METHOD(FolderFixture, "a file can be read and replaced by others at the same time") {
    REQUIRE(files.writeAtomic(path("shared"), std::string(200'000, 'a')).ok());
    constexpr int rounds = 200;
    int failed = 0;
    std::thread other([&] {
        const ThreadCleanup cleanup;
        for (int i = 0; i < rounds; ++i) {
            failed += files.writeAtomic(path("shared"), std::string(300'000, 'b')).ok() ? 0 : 1;
        }
    });
    int broken = 0;
    for (int i = 0; i < rounds; ++i) {
        const auto text = files.readText(path("shared"));
        broken += text && isWhole(*text) ? 0 : 1;
        broken += files.writeAtomic(path("shared"), std::string(200'000, 'a')).ok() ? 0 : 1;
    }
    other.join();
    CHECK(failed == 0);
    CHECK(broken == 0);
}

TEST_CASE_METHOD(FolderFixture, "only one holder can lock a file at a time") {
    auto first = files.lock(path("a.lock"));
    REQUIRE(first.ok());
    const auto second = files.lock(path("a.lock"));
    REQUIRE_FALSE(second.ok());
    CHECK(second.error().code() == ErrorCode::Unavailable);
    first->reset();
    CHECK(files.lock(path("a.lock")).ok());
}

TEST_CASE_METHOD(FolderFixture, "moving a file or folder never replaces another one") {
    REQUIRE(files.createFolder(path("a/deep")).ok());
    REQUIRE(files.writeAtomic(path("a/deep/x.txt"), std::string_view("x")).ok());
    REQUIRE(files.writeAtomic(path("y.txt"), std::string_view("y")).ok());

    REQUIRE(files.move(path("a"), path("b")).ok());
    CHECK(files.readText(path("b/deep/x.txt")).value() == "x");
    CHECK_FALSE(files.isFolder(path("a")));

    const auto taken = files.move(path("b/deep/x.txt"), path("y.txt"));
    REQUIRE_FALSE(taken.ok());
    CHECK(taken.error().code() == ErrorCode::AlreadyExists);
    CHECK(files.readText(path("y.txt")).value() == "y");
    CHECK(files.move(path("missing"), path("z")).error().code() == ErrorCode::NotFound);
}

TEST_CASE_METHOD(FolderFixture, "a file can be renamed to other upper and lower case letters") {
    REQUIRE(files.writeAtomic(path("hero.png"), std::string_view("x")).ok());
    REQUIRE(files.move(path("hero.png"), path("Hero.png")).ok());
    const auto entries = files.list(root.generic_string()).value();
    REQUIRE(entries.size() == 1);
    CHECK(entries[0].name == "Hero.png");
}

TEST_CASE_METHOD(FolderFixture, "a folder is copied and removed with everything in it") {
    REQUIRE(files.createFolder(path("a/deep")).ok());
    REQUIRE(files.writeAtomic(path("a/deep/x.txt"), std::string_view("x")).ok());
    REQUIRE(files.copy(path("a"), path("b")).ok());
    CHECK(files.readText(path("b/deep/x.txt")).value() == "x");
    CHECK(files.copy(path("a"), path("b")).error().code() == ErrorCode::AlreadyExists);
    CHECK_FALSE(files.copy(path("a"), path("a/inside")).ok());

    REQUIRE(files.removeAll(path("a")).ok());
    CHECK_FALSE(files.isFolder(path("a")));
    CHECK(files.isFile(path("b/deep/x.txt")));
    CHECK(files.removeAll(path("a")).ok());
}

TEST_CASE_METHOD(FolderFixture, "a part of a file is read, and never more than there is") {
    REQUIRE(files.writeAtomic(path("a.txt"), std::string_view("0123456789")).ok());
    const auto part = files.readPart(path("a.txt"), 3, 4).value();
    CHECK(std::string(reinterpret_cast<const char*>(part.data()), part.size()) == "3456");
    CHECK(files.readPart(path("a.txt"), 10, 0).value().empty());
    CHECK_FALSE(files.readPart(path("a.txt"), 8, 3).ok());
    CHECK_FALSE(files.readPart(path("a.txt"), 11, 0).ok());
    CHECK_FALSE(files.readPart(path("a.txt"), 1, ~std::uint64_t{0}).ok());
}

TEST_CASE_METHOD(FolderFixture, "a file that is written in pieces only stays when it is finished") {
    const auto bytes = std::as_bytes(std::span("abc", 3));
    {
        const auto writer = files.create(path("a.txt")).value();
        REQUIRE(writer->write(bytes).ok());
        REQUIRE(writer->write(bytes).ok());
        REQUIRE(writer->finish().ok());
    }
    {
        const auto writer = files.create(path("b.txt")).value();
        REQUIRE(writer->write(bytes).ok());
    }
    CHECK(files.readText(path("a.txt")).value() == "abcabc");
    CHECK_FALSE(files.isFile(path("b.txt")));
    CHECK_FALSE(files.create(path("missing/a.txt")).ok());
}

TEST_CASE("a program that was started returns its output and exit code") {
    const auto version = runProgram({MUTT_CMAKE, "--version"});
    REQUIRE(version.ok());
    CHECK(version->exitCode == 0);
    CHECK(version->output.find("cmake version") != std::string::npos);
    CHECK(runProgram({MUTT_CMAKE, "-E", "false"}).value().exitCode != 0);
    CHECK_FALSE(runProgram({"no-such-program"}).ok());
}

TEST_CASE("a program that does not end is stopped") {
    using namespace std::chrono_literals;
    // It would take a minute.
    const auto stopped = runProgram({MUTT_CMAKE, "-E", "sleep", "60"}, 100ms);
    REQUIRE_FALSE(stopped.ok());
    CHECK(stopped.error().text().find("did not end") != std::string::npos);
}
