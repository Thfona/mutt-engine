#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include "mutt/basenji/id.h"
#include "mutt/beagle/log.h"

using namespace mutt;
using namespace mutt::beagle;
using namespace std::chrono_literals;

namespace {

struct TemporaryFolder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("mutt-log-" + Id64::random().toString());
    TemporaryFolder() { std::filesystem::create_directories(path); }
    ~TemporaryFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::string file(const char* name) const { return (path / name).generic_string(); }
};

std::string readFile(const std::string& path) {
    std::ifstream stream(path, std::ios::binary);
    std::stringstream text;
    text << stream.rdbuf();
    return text.str();
}

struct LoggerFixture {
    Logger logger;
    std::shared_ptr<MemorySink> memory = std::make_shared<MemorySink>();
    std::chrono::system_clock::time_point time{std::chrono::hours(24)};
    LoggerFixture() {
        logger.addSink(memory);
        logger.setClock([this] { return time; });
    }
};

}  // namespace

TEST_CASE_METHOD(LoggerFixture, "a message has a severity, category, and timestamp, and reaches the file") {
    TemporaryFolder folder;
    logger.write(Severity::Warning, "labrador", "logged before the file was opened");
    REQUIRE(logger.openFile(folder.file("game.log")));
    time += 125ms;
    logger.write(Severity::Error, "script", "something failed");

    const auto messages = memory->messages();
    REQUIRE(messages.size() == 2);
    CHECK(messages[1].severity == Severity::Error);
    CHECK(messages[1].category == "script");
    CHECK(messages[1].time == time);

    // Warnings and errors are flushed at once, so the file can be read while it is still open.
    const std::string text = readFile(folder.file("game.log"));
    // The day depends on the time zone.
    CHECK(text.find("INFO    [beagle] the log starts on 1970-01-0") < text.find('\n'));
    CHECK(text.find("WARNING [labrador] logged before the file was opened\n") != std::string::npos);
    CHECK(text.find(".125 ERROR   [script] something failed\n") != std::string::npos);
}

TEST_CASE_METHOD(LoggerFixture, "a warning is in the file at once") {
    TemporaryFolder folder;
    REQUIRE(logger.openFile(folder.file("game.log")));
    logger.write(Severity::Warning, "test", "careful");
    CHECK(readFile(folder.file("game.log")).find("careful") != std::string::npos);
}

TEST_CASE("the previous five log files are kept") {
    TemporaryFolder folder;
    for (int i = 0; i < 8; ++i) {
        Logger logger;
        REQUIRE(logger.openFile(folder.file("game.log")));
        logger.write(Severity::Info, "test", "run " + std::to_string(i));
    }
    CHECK(readFile(folder.file("game.log")).find("run 7") != std::string::npos);
    CHECK(readFile(folder.file("game.1.log")).find("run 6") != std::string::npos);
    CHECK(readFile(folder.file("game.5.log")).find("run 2") != std::string::npos);
    CHECK_FALSE(std::filesystem::exists(folder.path / "game.6.log"));
}

TEST_CASE("a second copy of a program keeps the log that the first one still writes") {
    TemporaryFolder folder;
    Logger first;
    REQUIRE(first.openFile(folder.file("game.log")));
    first.write(Severity::Warning, "test", "before");

    Logger second;
    REQUIRE(second.openFile(folder.file("game.log")));
    first.write(Severity::Warning, "test", "after");
    second.write(Severity::Warning, "test", "other");

    const std::string kept = readFile(folder.file("game.1.log"));
    CHECK(kept.find("before") != std::string::npos);
    CHECK(kept.find("after") != std::string::npos);
    const std::string current = readFile(folder.file("game.log"));
    CHECK(current.find("other") != std::string::npos);
    CHECK(current.find("after") == std::string::npos);
}

TEST_CASE("a log file that cannot be opened is reported") {
    Logger logger;
    CHECK_FALSE(logger.openFile("/no-such-folder-for-mutt/game.log").ok());
}

TEST_CASE_METHOD(LoggerFixture, "messages below the minimum severity are dropped") {
    logger.setMinimumSeverity(Severity::Warning);
    logger.write(Severity::Info, "test", "quiet");
    logger.write(Severity::Warning, "test", "loud");
    CHECK_FALSE(memory->contains("quiet"));
    CHECK(memory->contains("loud"));
}

TEST_CASE_METHOD(LoggerFixture, "a repeated message is written once, then summarized") {
    for (int i = 0; i < 144; ++i) {
        logger.writeRepeating("coin.lua:3", Severity::Error, "script", "coin.lua:3: oops\nstack trace");
    }
    CHECK(memory->messages().size() == 1);

    time += 1s;
    logger.flushRepeated();
    REQUIRE(memory->messages().size() == 2);
    CHECK(memory->messages()[1].text == "coin.lua:3: oops (repeated 143 times)");

    // After a quiet second, the next message is written in full again.
    time += 1s;
    logger.flushRepeated();
    logger.writeRepeating("coin.lua:3", Severity::Error, "script", "coin.lua:3: oops\nstack trace");
    REQUIRE(memory->messages().size() == 3);
    CHECK(memory->messages()[2].text == "coin.lua:3: oops\nstack trace");
}

TEST_CASE_METHOD(LoggerFixture, "a repeated message is written in full again once it was forgotten") {
    const auto repeat = [&] { logger.writeRepeating("coin.lua:3", Severity::Error, "script", "coin.lua:3: oops\nstack trace"); };
    repeat();
    repeat();

    logger.forgetRepeated();
    repeat();

    REQUIRE(memory->messages().size() == 3);
    CHECK(memory->messages()[1].text == "coin.lua:3: oops (repeated 1 times)");
    CHECK(memory->messages()[2].text == "coin.lua:3: oops\nstack trace");
}

TEST_CASE("messages from several threads are complete and keep their order per thread") {
    TemporaryFolder folder;
    constexpr int threadCount = 4;
    constexpr int perThread = 500;
    {
        Logger logger;
        REQUIRE(logger.openFile(folder.file("game.log")));
        std::vector<std::thread> threads;
        for (int t = 0; t < threadCount; ++t) {
            threads.emplace_back([&logger, t] {
                for (int i = 0; i < perThread; ++i) {
                    logger.write(Severity::Info, "t" + std::to_string(t), std::to_string(i) + " end");
                }
            });
        }
        for (auto& thread : threads) {
            thread.join();
        }
    }
    std::ifstream stream(folder.file("game.log"));
    std::vector<int> next(threadCount, 0);
    std::string line;
    REQUIRE(std::getline(stream, line));  // when the log starts
    while (std::getline(stream, line)) {
        const auto open = line.find("[t");
        REQUIRE(open != std::string::npos);
        const int thread = line[open + 2] - '0';
        REQUIRE(line.substr(open + 5) == std::to_string(next[static_cast<std::size_t>(thread)]++) + " end");
    }
    for (int count : next) {
        CHECK(count == perThread);
    }
}

TEST_CASE("severity names can be read back") {
    CHECK(parseSeverity("warning") == Severity::Warning);
    CHECK_FALSE(parseSeverity("loud"));
}
