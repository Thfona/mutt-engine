#include <algorithm>
#include <chrono>
#include <format>
#include <utility>

#include "mutt/engine/check.h"
#include "mutt/engine/window_settings.h"
#include "mutt/greyhound/time_service.h"
#include "mutt/papillon/ui_service.h"
#include "running_game.h"
#include "tool_lists.h"

namespace mutt::kelpie {
namespace {

using collie::Array;
using collie::Object;

constexpr int mostFrames = 3600;
constexpr int longestSide = 1920;

Array toArray(const auto& texts) {
    Array array;
    for (const std::string& text : texts) {
        array.emplace_back(text);
    }
    return array;
}

// Where the game is now, and what its scripts wrote meanwhile.
Object describeGame(const RunningGame& game, const LogWatch& scripts) {
    const corgi::World& world = game.objects().world();
    Object result;
    result.set("game", game.name());
    result.set("frame", game.frames());
    result.set("seconds", game.frames() * RunningGame::secondsPerFrame);
    Array scenes;
    for (const auto& scene : world.scenes()) {
        scenes.emplace_back(scene->path());
    }
    result.set("scenes", std::move(scenes));
    if (const corgi::GameObject* focused = world.find(world.service<papillon::UiService>()->focused())) {
        result.set("focus", pathOf(*focused));
    }
    if (!game.held().empty()) {
        result.set("held", toArray(game.held()));
    }
    if (game.hasEnded()) {
        result.set("ended", true);
    }
    if (const auto lines = scripts.lines(); !lines.empty()) {
        result.set("printed", toArray(lines));
    }
    return result;
}

Result<Reply> checkProject(Workspace& workspace, const Arguments&) {
    // As a new program would see it.
    const auto platform = newfoundland::createNullPlatform();
    EngineOptions options;
    MUTT_TRY_ASSIGN(options.project, loadProject(workspace.files(), workspace.options().folder));
    options.userFolder = userFolderOf(workspace.options());
    options.indexSource = labrador::IndexSource::View;
    if (workspace.options().modules) {
        options.modules = workspace.options().modules();
    }
    MUTT_TRY_ASSIGN(const auto engine, Engine::create(*platform, std::move(options)));
    const AssetCheck check = checkAssets(*engine);
    Object result;
    result.set("assets", static_cast<std::int64_t>(check.checked));
    result.set("broken", static_cast<std::int64_t>(check.failed));
    return Reply{.data = std::move(result)};
}

Result<Reply> startGame(Workspace& workspace, const Arguments& arguments) {
    GameStart how{.scene = arguments.text("scene"), .keepSaves = arguments.flag("keep_saves")};
    if (!how.scene.empty()) {
        MUTT_TRY(workspace.realPath(how.scene));
    }
    MUTT_TRY_ASSIGN(const WindowSettings window, readWindowSettings(workspace.engine().project()));
    const double shrink = std::min(1.0, static_cast<double>(longestSide) / std::max(window.width, window.height));
    how.size = {static_cast<int>(arguments.integer("width", std::max(1, static_cast<int>(window.width * shrink)))),
                static_cast<int>(arguments.integer("height", std::max(1, static_cast<int>(window.height * shrink))))};

    workspace.endGame();
    const LogWatch scripts(LogWatch::Kind::Scripts);
    const auto gpu = workspace.gpu();
    MUTT_TRY_ASSIGN(auto game, RunningGame::start(workspace.options(), gpu ? *gpu : nullptr, workspace.nextGameName(), how));
    Object result = describeGame(*game, scripts);
    result.set("width", how.size.width);
    result.set("height", how.size.height);
    workspace.setGame(std::move(game));
    return Reply{.data = std::move(result)};
}

Result<Reply> playGame(Workspace& workspace, const Arguments& arguments) {
    MUTT_TRY_ASSIGN(RunningGame* const game, workspace.game(arguments.text("game")));
    if (game->hasEnded()) {
        return Error(ErrorCode::Unavailable, "the game has ended itself. Start it again");
    }
    const std::vector<Arguments> steps = arguments.list("steps");
    std::int64_t wanted = 0;
    for (const Arguments& step : steps) {
        for (const std::string_view list : {"press", "release"}) {
            for (const std::string& input : step.texts(list)) {
                MUTT_TRY(RunningGame::checkInput(input));
            }
        }
        wanted += step.integer("frames", 1);
    }
    if (wanted > mostFrames) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("one call runs at most {} frames, which is a minute of the game, and not {}", mostFrames,
                                 wanted));
    }

    const LogWatch scripts(LogWatch::Kind::Scripts);
    const auto start = std::chrono::steady_clock::now();
    const int before = game->frames();
    game->takeChanges();
    std::vector<std::string> notes;
    const auto play = [&] {
        for (const Arguments& step : steps) {
            if (step.has("pointer")) {
                game->movePointer(step.point("pointer", {}));
            }
            for (const std::string& input : step.texts("release")) {
                game->setPressed(input, false);
            }
            for (const std::string& input : step.texts("press")) {
                game->setPressed(input, true);
            }
            if (step.has("text") && !game->type(step.text("text"))) {
                notes.push_back(std::format("No text field had the focus in frame {}, so \"{}\" went nowhere",
                                            game->frames(), step.text("text")));
            }
            for (std::int64_t left = step.integer("frames", 1); left > 0; --left) {
                if (!game->runFrame()) {
                    return;
                }
                if (std::chrono::steady_clock::now() - start > workspace.options().patience) {
                    notes.push_back("This took too long, so the rest of the steps was left out. The game can go on");
                    return;
                }
            }
        }
    };
    play();
    Object result = describeGame(*game, scripts);
    result.set("framesRun", game->frames() - before);
    if (!notes.empty()) {
        result.set("notes", toArray(notes));
    }
    return Reply{.data = std::move(result)};
}

Result<Reply> gamePicture(Workspace& workspace, const Arguments& arguments) {
    MUTT_TRY(workspace.gpu());
    MUTT_TRY_ASSIGN(RunningGame* const game, workspace.game(arguments.text("game")));
    Reply reply;
    MUTT_TRY_ASSIGN(reply.picture, game->picture());
    reply.text = std::format("Frame {}", game->frames());
    return reply;
}

Result<Reply> stopGame(Workspace& workspace, const Arguments& arguments) {
    MUTT_TRY_ASSIGN(const RunningGame* const game, workspace.game(arguments.text("game")));
    Object result;
    result.set("stopped", game->name());
    workspace.endGame();
    return Reply{.data = std::move(result)};
}

}  // namespace

std::vector<Tool> runningTools(Workspace& workspace) {
    using Type = Argument::Type;
    const auto bind = [&workspace](Result<Reply> (*function)(Workspace&, const Arguments&)) {
        return [&workspace, function](const Arguments& arguments) { return function(workspace, arguments); };
    };
    const Argument game{"game", Type::Text, "The name that start_game returned", true};
    return {
        {.name = "check_project",
         .title = "Check the project",
         .description = "Loads every asset, and checks the syntax of every script. Does not run the game.",
         .run = bind(checkProject)},
        {.name = "start_game",
         .title = "Start the game",
         .description = "Starts the game without a window and sound, and runs its first frame. Time only passes in "
                        "play_game. Ends the game that ran before. The saves of real players are never used.",
         .arguments = {{"scene", Type::Text, "Such as res://scenes/main.scene. The first scene if it is left out"},
                       {"width", Type::Integer, "Of the window in pixels. The project decides if it is left out", false,
                        64, longestSide},
                       {"height", Type::Integer, "The same for its height", false, 64, longestSide},
                       {"keep_saves", Type::Flag, "Go on with what the last game saved. Otherwise nothing is saved yet"}},
         .run = bind(startGame)},
        {.name = "play_game",
         .title = "Play the game",
         .description = "Gives input to the running game and lets time pass, in frames of 1/60 second. The answer has what "
                        "scripts printed. Use read_scene, read_object, and game_picture to see what happened.",
         .arguments =
             {game,
              {.name = "steps",
               .type = Type::List,
               .description = "Carried out in this order. At most 3600 frames together",
               .required = true,
               .fields =
                   {{"press", Type::Texts,
                     "Inputs that are held from now on, such as key:Space, key:Left, mouse:Left, pad:South, or "
                     "pad:-LeftStickX for left. pad2:South is on a second gamepad, for another player. mouse:WheelUp turns the "
                     "wheel by one step"},
                    {"release", Type::Texts, "Inputs that are let go"},
                    {"pointer", Type::Point, "Moves the mouse to this pixel of the picture, from the top left"},
                    {"text", Type::Text, "Typed into the text field that has the focus"},
                    {"frames", Type::Integer, "How many frames run then. 1 if it is left out", false, 1, mostFrames}}}},
         .run = bind(playGame)},
        {.name = "game_picture",
         .title = "Picture of the game",
         .description = "What the player saw in the last frame.",
         .arguments = {game},
         .run = bind(gamePicture)},
        {.name = "stop_game",
         .title = "Stop the game",
         .description = "Ends the running game.",
         .arguments = {game},
         .run = bind(stopGame)},
    };
}

}  // namespace mutt::kelpie
