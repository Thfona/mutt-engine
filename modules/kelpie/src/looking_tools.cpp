#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <utility>

#include "describe.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/engine/window_settings.h"
#include "mutt/papillon/localization.h"
#include "mutt/papillon/ui_service.h"
#include "mutt/shepherd/canvas_tools.h"
#include "mutt/shepherd/inspection.h"
#include "mutt/shepherd/scene_queries.h"
#include "picture.h"
#include "running_game.h"
#include "tool_lists.h"

namespace mutt::kelpie {
namespace {

using collie::Array;
using collie::Object;
using corgi::GameObject;

constexpr int maximumObjects = 300;
constexpr std::int64_t maximumLines = 2'000;
constexpr std::size_t maximumText = 60'000;

int countBelow(const GameObject& object) {
    int count = 0;
    for (const auto& child : object.children()) {
        count += 1 + countBelow(*child);
    }
    return count;
}

class TreeWriter {
public:
    explicit TreeWriter(std::int64_t depth) : depth_(depth) {}

    Object write(const GameObject& object, std::int64_t level = 1) {
        ++shown_;
        Object entry;
        entry.set("name", object.name());
        entry.set("id", object.fileId().toString());
        if (!object.active()) {
            entry.set("active", false);
        }
        if (const corgi::PrefabLink* link = object.prefab(); link && link->asset.slot()) {
            entry.set("prefab", link->asset.slot()->path());
        }
        Array components;
        for (const corgi::Component* component : object.allComponents()) {
            if (component != &object.transform()) {
                components.emplace_back(titleOf(*component));
            }
        }
        entry.set("components", std::move(components));
        Array children;
        int hidden = 0;
        for (const auto& child : object.children()) {
            if (level < depth_ && shown_ < maximumObjects) {
                children.emplace_back(write(*child, level + 1));
            } else {
                hidden += 1 + countBelow(*child);
            }
        }
        if (!children.empty()) {
            entry.set("children", std::move(children));
        }
        if (hidden > 0) {
            entry.set("notShown", hidden);
            isCut_ = true;
        }
        return entry;
    }

    bool isFull() const { return shown_ >= maximumObjects; }
    bool isCut() const { return isCut_; }

private:
    std::int64_t depth_;
    int shown_ = 0;
    bool isCut_ = false;
};

// What a tool looks at: a file, or the game that runs.
struct Shown {
    std::unique_ptr<shepherd::SceneObjects> file;
    const RunningGame* game = nullptr;

    const shepherd::SceneObjects& objects() const { return game ? game->objects() : *file; }
};

Result<Shown> shownBy(Workspace& workspace, const Arguments& arguments) {
    if (arguments.has("path") == arguments.has("game")) {
        return Error(ErrorCode::InvalidArgument, "give either \"path\" or \"game\"");
    }
    Shown shown;
    if (arguments.has("game")) {
        MUTT_TRY_ASSIGN(shown.game, workspace.game(arguments.text("game")));
    } else {
        MUTT_TRY_ASSIGN(shown.file, workspace.open(arguments.text("path")));
    }
    return shown;
}

Result<Reply> readScene(Workspace& workspace, const Arguments& arguments) {
    MUTT_TRY_ASSIGN(const Shown shown, shownBy(workspace, arguments));
    TreeWriter writer(arguments.integer("depth", 100));
    Array objects;
    int hidden = 0;
    if (arguments.has("object")) {
        MUTT_TRY_ASSIGN(const GameObject* const root, findObject(shown.objects(), arguments.text("object")));
        objects.emplace_back(writer.write(*root));
    } else {
        for (const auto& scene : shown.objects().world().scenes()) {
            for (const auto& root : scene->roots()) {
                if (writer.isFull()) {
                    hidden += 1 + countBelow(*root);
                } else {
                    objects.emplace_back(writer.write(*root));
                }
            }
        }
    }
    Object result;
    result.set("path", shown.objects().scene().path());
    result.set("objects", std::move(objects));
    if (hidden > 0) {
        result.set("notShown", hidden);
    }
    if (hidden > 0 || writer.isCut()) {
        result.set("note", "\"notShown\" is the number of objects that were left out. Give one as \"object\" to see what is "
                           "below it, or choose a small depth to see all parts of a large scene");
    }
    return Reply{.data = std::move(result)};
}

Result<Reply> readObject(Workspace& workspace, const Arguments& arguments) {
    MUTT_TRY_ASSIGN(const Shown shown, shownBy(workspace, arguments));
    MUTT_TRY_ASSIGN(const GameObject* const object, findObject(shown.objects(), arguments.text("object")));
    Object result;
    result.set("path", pathOf(*object));
    result.set("id", object->fileId().toString());
    result.set("active", object->active());
    if (object->runWhilePaused()) {
        result.set("runWhilePaused", true);
    }
    if (const corgi::PrefabLink* link = object->prefab(); link && link->asset.slot()) {
        result.set("prefab", link->asset.slot()->path());
    }
    const Vec2 position = object->transform().worldPosition();
    result.set("worldPosition", Array{position.x, position.y});
    result.set("components", describeComponents(*object, shown.game != nullptr));
    if (const std::string problem = shepherd::problemOf(*object); !problem.empty()) {
        result.set("problem", problem);
    }
    return Reply{.data = std::move(result)};
}

// Draws into a texture and returns it as a PNG file.
template <class Draw>
Result<std::vector<std::byte>> drawPicture(dalmatian::GpuDevice& gpu, newfoundland::PixelSize size, Draw&& draw) {
    MUTT_TRY_ASSIGN(const dalmatian::TextureId texture, gpu.createTexture({.size = size, .target = true}));
    auto picture = [&]() -> Result<std::vector<std::byte>> {
        MUTT_TRY(gpu.beginFrame());
        const Result<void> drawn = draw(dalmatian::RenderTarget{texture, size, dalmatian::TextureFormat::Rgba8});
        const Result<void> ended = gpu.endFrame();
        MUTT_TRY(drawn);
        MUTT_TRY(ended);
        return readPicture(gpu, texture, size);
    }();
    gpu.destroyTexture(texture);
    return picture;
}

bool hasTranslations(const GameObject& root) {
    bool found = false;
    corgi::forEachInTree(root, [&](const GameObject& object) {
        found = found || object.hasComponent<papillon::LocalizedText>();
    });
    return found;
}

Result<Reply> drawScene(Workspace& workspace, const Arguments& arguments) {
    MUTT_TRY_ASSIGN(dalmatian::GpuDevice* const gpu, workspace.gpu());
    MUTT_TRY_ASSIGN(const auto scene, workspace.open(arguments.text("path")));
    corgi::World& world = scene->world();
    auto& rendering = *world.service<dalmatian::RenderingService>();
    const int width = static_cast<int>(arguments.integer("width_pixels", 960));

    std::vector<Id64> shown;
    if (arguments.has("object")) {
        MUTT_TRY_ASSIGN(const GameObject* const object, findObject(*scene, arguments.text("object")));
        shown.push_back(object->fileId());
        if (object->hasComponent<papillon::Canvas>()) {
            // In the shape of the project's window, as the player will see it.
            MUTT_TRY_ASSIGN(const WindowSettings window, readWindowSettings(workspace.engine().project()));
            const shepherd::GameSize shape{"", shepherd::GameSize::Kind::Resolution, {window.width, window.height}};
            const auto canvas = shepherd::previewCanvas(*scene, object->fileId(), shape);
            if (!canvas) {
                return Error(ErrorCode::Unsupported, "this canvas cannot be shown");
            }
            const newfoundland::PixelSize size{width, std::max(1, width * window.height / window.width)};
            const dalmatian::View view{.position = {}, .height = canvas->size.y};
            Reply reply;
            MUTT_TRY_ASSIGN(reply.picture, drawPicture(*gpu, size, [&](const dalmatian::RenderTarget& target) -> Result<void> {
                MUTT_TRY(rendering.renderer().draw(dalmatian::RenderList(), view, target, Color{0.18f, 0.19f, 0.22f, 1.0f}));
                return world.service<papillon::UiService>()->drawPreview(
                    object->handle(), shepherd::pictureFor(*scene, shape), view, target);
            }));
            reply.text = std::format("The canvas alone, {} by {} UI units. Its corner at the top left is at pixel 0, 0.",
                                     canvas->size.x, canvas->size.y);
            if (hasTranslations(*object)) {
                reply.text += " Texts with a LocalizedText are missing, because only a running game fills them in.";
            }
            return reply;
        }
    } else {
        for (const auto& root : scene->scene().roots()) {
            shown.push_back(root->fileId());
        }
    }

    // What is shown decides the shape of the picture, within limits.
    const Rect bounds = shepherd::boundsOf(*scene, shown).value_or(Rect{-5, -5, 10, 10});
    const bool isPlace = arguments.has("center") || arguments.has("height");
    constexpr float border = 1.05f;
    const Vec2 around = Vec2{std::max(bounds.width, 1.0f), std::max(bounds.height, 1.0f)} * border;
    const float shape = isPlace ? 16.0f / 9.0f : std::clamp(around.x / around.y, 0.75f, 4.0f);
    const newfoundland::PixelSize size{width, std::max(1, static_cast<int>(std::lround(static_cast<float>(width) / shape)))};
    const dalmatian::View view{
        .position = arguments.point("center", bounds.center()),
        .height = static_cast<float>(arguments.number("height", std::max(around.y, around.x / shape)))};

    const dalmatian::Camera* camera = dalmatian::Camera::find(world);
    const Color background = camera ? camera->background() : Color{0.18f, 0.19f, 0.22f, 1.0f};
    Reply reply;
    MUTT_TRY_ASSIGN(reply.picture, drawPicture(*gpu, size, [&](const dalmatian::RenderTarget& target) {
        return rendering.draw(view, target, background, 1.0f);
    }));
    const Vec2 visible = view.size(size);
    Object data;
    data.set("center", Array{view.position.x, view.position.y});
    data.set("left", view.position.x - visible.x / 2);
    data.set("right", view.position.x + visible.x / 2);
    data.set("bottom", view.position.y - visible.y / 2);
    data.set("top", view.position.y + visible.y / 2);
    data.set("pixelsPerUnit", static_cast<float>(size.height) / view.height);
    reply.data = std::move(data);

    std::string canvases;
    world.each<papillon::Canvas>([&](papillon::Canvas& canvas) {
        canvases += (canvases.empty() ? "" : ", ") + pathOf(canvas.gameObject());
    });
    if (!canvases.empty()) {
        reply.text = "Menus and displays are not in this picture. Give one of these as \"object\" to see it: " + canvases;
    }
    return reply;
}

Result<Reply> readFile(Workspace& workspace, const Arguments& arguments) {
    const std::string path = arguments.text("path");
    MUTT_TRY_ASSIGN(const std::string text, workspace.readText(path));
    const std::int64_t first = arguments.integer("first_line", 1);
    const std::int64_t count = arguments.integer("lines", 400);
    std::string shown;
    std::int64_t number = 1;
    std::int64_t last = 0;
    for (std::size_t start = 0; start < text.size(); ++number) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        if (number >= first && number < first + count && shown.size() < maximumText) {
            std::string_view line = std::string_view(text).substr(start, end - start);
            if (line.ends_with('\r')) {
                line.remove_suffix(1);
            }
            if (line.size() > maximumText) {
                return Error(ErrorCode::Unsupported, std::format("line {} has {} characters, which is too long to show",
                                                                 number, line.size()));
            }
            shown += std::format("{}\t{}\n", number, line);
            last = number;
        }
        start = end + 1;
    }
    const std::int64_t total = number - 1;
    if (shown.empty()) {
        return Reply{.text = total == 0 ? path + " is empty" : std::format("{} has only {} lines", path, total)};
    }
    if (last < total) {
        shown += std::format("(the file has {} lines. Go on with first_line {})\n", total, last + 1);
    }
    return Reply{.text = std::move(shown)};
}

}  // namespace

std::vector<Tool> lookingTools(Workspace& workspace) {
    using Type = Argument::Type;
    const Argument path{"path", Type::Text, "A scene or prefab, such as res://scenes/main.scene", true};
    Argument source = path;
    source.required = false;
    const Argument game{"game", Type::Text, "In place of path: the game that start_game returned, as it is now"};
    const char* names = "The ID of an object, or its path in the tree, such as Level/Player";
    return {
        {.name = "read_scene",
         .title = "Read a scene",
         .description = "The tree of objects in a scene, prefab, or running game, with their IDs, components, and prefabs.",
         .arguments = {source,
                       game,
                       {"object", Type::Text, "Only this object and what is below it, by its ID or path in the tree"},
                       {"depth", Type::Integer, "How many levels of the tree to show", false, 1, 100}},
         .run = [&workspace](const Arguments& arguments) { return readScene(workspace, arguments); }},
        {.name = "read_object",
         .title = "Read an object",
         .description = "Every component of an object in a scene, prefab, or running game, with the values of all "
                        "properties. In a game also those that are not saved, such as a velocity.",
         .arguments = {source, game, {"object", Type::Text, names, true}},
         .run = [&workspace](const Arguments& arguments) { return readObject(workspace, arguments); }},
        {.name = "draw_scene",
         .title = "Draw a scene",
         .description = "A picture of a scene or prefab as it is in the file, without running it. Without a place, "
                        "everything is shown. The answer says which part of the world is visible. Y points up.",
         .arguments = {path,
                       {"object", Type::Text, "Look at this object. For one with a Canvas, a picture of that menu alone"},
                       {"center", Type::Point, "The world position in the middle, such as [0, 1.5]"},
                       {"height", Type::Number, "How many world units are visible from bottom to top", false, 0.01, 100'000},
                       {"width_pixels", Type::Integer, "Of the picture. 960 if it is left out", false, 64, 1920}},
         .run = [&workspace](const Arguments& arguments) { return drawScene(workspace, arguments); }},
        {.name = "read_file",
         .title = "Read a file",
         .description = "A text file of the project with line numbers, such as a script or shader.",
         .arguments = {{"path", Type::Text, "Such as res://scripts/player.lua", true},
                       {"first_line", Type::Integer, "Where to start", false, 1},
                       {"lines", Type::Integer, "How many. 400 if it is left out", false, 1,
                        static_cast<double>(maximumLines)}},
         .run = [&workspace](const Arguments& arguments) { return readFile(workspace, arguments); }},
    };
}

}  // namespace mutt::kelpie
