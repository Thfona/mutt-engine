#include <SDL3/SDL.h>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>

#include "mutt/basenji/assert.h"
#include "mutt/basenji/id.h"
#include "mutt/newfoundland/icon.h"
#include "mutt/newfoundland/platform.h"

using namespace mutt;
using namespace mutt::newfoundland;

TEST_CASE("injected events arrive in order, once") {
    auto platform = createNullPlatform();
    platform->push(KeyEvent{Key::Space, true});
    platform->push(MouseMoveEvent{{10, 20}, {1, 2}});
    CHECK(platform->events().empty());

    const auto events = platform->pumpEvents();
    REQUIRE(events.size() == 2);
    CHECK(std::get<KeyEvent>(events[0]).key == Key::Space);
    CHECK(std::get<MouseMoveEvent>(events[1]).position == Vec2{10, 20});
    CHECK(platform->events().size() == 2);
    CHECK(platform->pumpEvents().empty());
}

TEST_CASE("the null platform has a clock and windows without a display") {
    auto platform = createNullPlatform();
    platform->advance(1'000);
    CHECK(platform->ticksNs() == 1'000);

    const WindowId window = platform->createWindow({.width = 320, .height = 200}).value();
    CHECK(platform->windowSize(window) == PixelSize{320, 200});
    platform->push(WindowResizedEvent{window, {640, 400}});
    platform->pumpEvents();
    CHECK(platform->windowSize(window) == PixelSize{640, 400});
}

TEST_CASE("every input name can be looked up again") {
    for (int i = 1; i < static_cast<int>(Key::Count); ++i) {
        const Key key = static_cast<Key>(i);
        CHECK(findKey(keyName(key)) == key);
    }
    for (int i = 0; i < static_cast<int>(GamepadButton::Count); ++i) {
        const auto button = static_cast<GamepadButton>(i);
        CHECK(findGamepadButton(gamepadButtonName(button)) == button);
    }
    CHECK(findKey("0") == Key::Digit0);
    CHECK(findGamepadAxis("LeftTrigger") == GamepadAxis::LeftTrigger);
    CHECK_FALSE(findKey("Unknown"));
    CHECK_FALSE(findMouseButton("Side"));
}

namespace {

// A real platform without a window, and a folder of its own.
struct Programs {
    Programs() {
        basenji::setMainThread();
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        auto created = createSdlPlatform();
        REQUIRE(created.ok());
        platform = std::move(created).value();
        std::filesystem::create_directories(folder);
    }
    ~Programs() {
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }
    std::string path(const char* name) const { return (folder / name).generic_string(); }
    // The program runs on its own, so its result takes a moment.
    bool appears(const char* name) const {
        for (int i = 0; i < 1000 && !std::filesystem::exists(folder / name); ++i) {
            SDL_Delay(10);
        }
        return std::filesystem::exists(folder / name);
    }

    std::unique_ptr<Platform> platform;
    std::filesystem::path folder = std::filesystem::temp_directory_path() / ("mutt programs " + Id64::random().toString());
};

}  // namespace

TEST_CASE("a program is started with its arguments as they are") {
    Programs programs;
    const char* name = "a $HOME & 'b'";
    REQUIRE(programs.platform->runCommand({MUTT_CMAKE, "-E", "touch", programs.path(name)}).ok());
    CHECK(programs.appears(name));
    CHECK_FALSE(programs.platform->runCommand({}).ok());
    CHECK_FALSE(programs.platform->runCommand({"mutt-program-that-does-not-exist"}).ok());
}

#ifdef _WIN32
TEST_CASE("the name of a file cannot run a command through a script of the Windows shell") {
    Programs programs;
    const std::string script = programs.path("editor.CMD");
    const std::string text = "@\"" MUTT_CMAKE "\" -E touch %*\r\n";
    REQUIRE(programs.platform->files().writeAtomic(script, std::string_view(text)).ok());
    const auto started = programs.platform->runCommand({script, programs.path("fine.lua")});
    INFO((started.ok() ? std::string() : started.error().text()));
    REQUIRE(started.ok());
    CHECK(programs.appears("fine.lua"));
    for (const char* name : {"a&calc.lua", "%PATH%.lua", "a|b", "a\"b", "a^b"}) {
        CAPTURE(name);
        const auto result = programs.platform->runCommand({script, programs.path(name)});
        REQUIRE_FALSE(result.ok());
        CHECK(result.error().code() == ErrorCode::InvalidArgument);
    }
}
#endif

TEST_CASE("an icon is made smaller without a dark edge, and only a square one is accepted") {
    // The left half is red, and the right half cannot be seen.
    const auto encode = [](int width, int height) {
        SDL_Surface* image = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
        const SDL_Rect left{0, 0, width / 2, height};
        SDL_FillSurfaceRect(image, nullptr, 0);
        SDL_FillSurfaceRect(image, &left, SDL_MapSurfaceRGBA(image, 255, 0, 0, 255));
        SDL_IOStream* stream = SDL_IOFromDynamicMem();
        SDL_SavePNG_IO(image, stream, false);
        std::vector<std::byte> bytes(static_cast<std::size_t>(SDL_TellIO(stream)));
        SDL_SeekIO(stream, 0, SDL_IO_SEEK_SET);
        SDL_ReadIO(stream, bytes.data(), bytes.size());
        SDL_CloseIO(stream);
        SDL_DestroySurface(image);
        return bytes;
    };
    const auto small = scaleIcon(encode(6, 6), 1);
    REQUIRE(small.ok());
    SDL_Surface* image = SDL_LoadPNG_IO(SDL_IOFromConstMem(small->data(), small->size()), true);
    REQUIRE(image);
    Uint8 color[4] = {};
    SDL_ReadSurfacePixel(image, 0, 0, &color[0], &color[1], &color[2], &color[3]);
    SDL_DestroySurface(image);
    CHECK(color[0] == 255);
    CHECK(color[3] == 128);
    CHECK(iconSize(encode(6, 6)).value() == 6);
    CHECK_FALSE(iconSize(encode(6, 4)).ok());
    CHECK_FALSE(iconSize({}).ok());
}

TEST_CASE("a window can fill the screen and become a window again, and the cursor can be hidden") {
    Programs programs;
    Platform& platform = *programs.platform;
    const auto window = platform.createWindow({.width = 320, .height = 200});
    REQUIRE(window.ok());
    CHECK_FALSE(platform.isFullscreen(*window));
    REQUIRE(platform.setFullscreen(*window, true).ok());
    platform.pumpEvents();
    CHECK(platform.isFullscreen(*window));
    REQUIRE(platform.setFullscreen(*window, false).ok());
    platform.pumpEvents();
    CHECK_FALSE(platform.isFullscreen(*window));
    CHECK(platform.windowSize(*window) == PixelSize{320, 200});
    CHECK_FALSE(platform.setFullscreen(WindowId::None, true).ok());

    platform.setCursorVisible(false);
    CHECK_FALSE(SDL_CursorVisible());
    platform.setCursorVisible(true);
    CHECK(SDL_CursorVisible());
}
