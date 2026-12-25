#include <algorithm>
#include <format>
#include <map>
#include <utility>

#include "describe.h"
#include "mutt/engine/version.h"
#include "mutt/husky/reference.h"
#include "mutt/kelpie/documentation.h"
#include "mutt/shepherd/inspection.h"
#include "tool_lists.h"

namespace mutt::kelpie {
namespace {

using collie::Array;
using collie::Object;
using collie::TypeInfo;
using collie::TypeKind;
using collie::Value;

constexpr std::size_t maximumAssets = 200;
constexpr std::size_t maximumFound = 8;
constexpr std::size_t maximumPart = 1'500;

Array listOf(const std::vector<std::string>& texts) {
    Array list;
    for (const std::string& text : texts) {
        list.emplace_back(text);
    }
    return list;
}

Result<Reply> projectInfo(const Workspace& workspace) {
    Engine& engine = workspace.engine();
    const Project& project = engine.project();
    Object info;
    info.set("name", project.name);
    info.set("startScene", project.startScene);
    info.set("engineVersion", std::string(engineVersion()));
    info.set("readOnly", workspace.options().readOnly);
    info.set("picturesPossible", workspace.gpu().ok());
    info.set("renderLayers", listOf(shepherd::namedChoices(engine, "renderLayers")));
    info.set("collisionLayers", listOf(shepherd::namedChoices(engine, "collisionLayers")));
    Object counts;
    std::map<std::string, int> types;
    for (const auto& entry : engine.assets().index().entries()) {
        ++types[engine.assets().typeOf(entry.first)];
    }
    for (const auto& type : types) {
        counts.set(type.first, type.second);
    }
    info.set("assets", std::move(counts));
    // The input actions and the languages are here, too.
    info.set("settings", project.sections);
    if (!project.modules.empty()) {
        info.set("modules", listOf(project.modules));
    }
    std::vector<std::string> problems = workspace.problems();
    for (const std::string& name : engine.missingModules()) {
        problems.push_back(std::format("error: the C++ module \"{}\" is not in this program. Its components do nothing",
                                       name));
    }
    info.set("problems", listOf(problems));
    return Reply{.data = std::move(info)};
}

Result<Reply> listAssets(const Workspace& workspace, const Arguments& arguments) {
    const labrador::AssetManager& assets = workspace.engine().assets();
    std::string folder = arguments.text("folder");
    if (!folder.empty() && !folder.ends_with('/')) {
        folder += '/';
    }
    const std::string type = arguments.text("type");
    if (!type.empty() && !assets.hasType(type)) {
        return Error(ErrorCode::NotFound,
                     std::format("there is no type of asset \"{}\". project_info names those of this project", type));
    }
    Array found;
    std::size_t left = 0;
    for (const auto& entry : assets.index().entries()) {
        const std::string& path = entry.first;
        const std::string pathType = assets.typeOf(path);
        if (!path.starts_with(folder) || (!type.empty() && pathType != type) ||
            !shepherd::matchesSearch(path.substr(path.rfind('/') + 1), arguments.text("name"))) {
            continue;
        }
        if (found.size() == maximumAssets) {
            ++left;
            continue;
        }
        Object asset;
        asset.set("path", path);
        asset.set("type", pathType);
        const auto file = assets.listing().files.find(path.substr(std::string_view("res://").size()));
        if (file != assets.listing().files.end()) {
            asset.set("bytes", static_cast<std::int64_t>(file->second.size));
        }
        found.emplace_back(std::move(asset));
    }
    Object result;
    result.set("assets", std::move(found));
    if (left > 0) {
        result.set("notShown", static_cast<std::int64_t>(left));
        result.set("note", "Use folder, type, or name to see the others");
    }
    return Reply{.data = std::move(result)};
}

Result<Reply> describeComponent(const Workspace& workspace, const Arguments& arguments) {
    const collie::TypeRegistry& registry = workspace.engine().registry();
    const std::string name = arguments.text("name");
    if (name.empty()) {
        Array components;
        for (const shepherd::ComponentChoice& choice : shepherd::componentChoices(registry)) {
            Object entry;
            entry.set("name", choice.name);
            entry.set("category", choice.category);
            entry.set("about", choice.description);
            components.emplace_back(std::move(entry));
        }
        Object result;
        result.set("components", std::move(components));
        return Reply{.data = std::move(result)};
    }
    for (const char* table : {"World", "Log"}) {
        if (name == table) {
            // Scripts get these from Husky itself, so the registry does not know them.
            MUTT_TRY_ASSIGN(std::string text, documentation().read("lua", name));
            return Reply{.text = std::move(text)};
        }
    }
    std::string similar;
    for (const auto& type : registry.types()) {
        if (type->name == name) {
            return Reply{.data = describeType(registry, *type)};
        }
        if (shepherd::matchesSearch(type->name, name) || shepherd::matchesSearch(name, type->name)) {
            similar += (similar.empty() ? "" : ", ") + type->name;
        }
    }
    return Error(ErrorCode::NotFound,
                 std::format("there is no component \"{}\". {}", name,
                             similar.empty() ? "Without a name, this tool lists all of them"
                                             : "These have similar names: " + similar));
}

Result<Reply> searchDocs(const Arguments& arguments) {
    const auto found = documentation().search(arguments.text("text"));
    if (found.empty()) {
        return Reply{.text = "No part of the documentation contains all of these words. Try fewer or other words, or read "
                             "a page with read_docs."};
    }
    std::string text;
    for (std::size_t i = 0; i < std::min(found.size(), maximumFound); ++i) {
        const Documentation::Section& section = *found[i];
        text += std::format("=== page \"{}\", heading \"{}\" ===\n", section.page, section.heading);
        if (section.text.size() <= maximumPart) {
            text += section.text;
        } else {
            const std::size_t end = section.text.rfind('\n', maximumPart);
            text += section.text.substr(0, end == std::string_view::npos ? 0 : end);
            text += "\n(shortened, read_docs shows all of it)\n";
        }
        text += '\n';
    }
    if (found.size() > maximumFound) {
        text += "More parts with these words:\n";
        for (std::size_t i = maximumFound; i < std::min<std::size_t>(found.size(), 30); ++i) {
            text += std::format("- page \"{}\", heading \"{}\"\n", found[i]->page, found[i]->heading);
        }
    }
    return Reply{.text = std::move(text)};
}

}  // namespace

std::vector<Tool> learningTools(Workspace& workspace) {
    using Type = Argument::Type;
    return {
        {.name = "project_info",
         .title = "Project info",
         .description = "The name, first scene, layers, input actions, languages, and other settings of the game project, "
                        "and problems that were found when it was opened. A good start.",
         .run = [&workspace](const Arguments&) { return projectInfo(workspace); }},
        {.name = "list_assets",
         .title = "List assets",
         .description = "The files that the game is made of, with their types and sizes. Paths start with res://, which is "
                        "the project folder.",
         .arguments = {{"folder", Type::Text, "Only this folder and those in it, such as res://scenes"},
                       {"type", Type::Text, "Only this type, such as Texture, Scene, Prefab, or Script"},
                       {"name", Type::Text, "Only files whose name contains this"}},
         .run = [&workspace](const Arguments& arguments) { return listAssets(workspace, arguments); }},
        {.name = "describe_component",
         .title = "Describe a component",
         .description = "The properties of a component with types, defaults, and limits, its methods for Lua, and its "
                        "events. Works for other types and services of the engine as well. Without a name, a list of "
                        "every component.",
         .arguments = {{"name", Type::Text, "Such as SpriteRenderer"}},
         .run = [&workspace](const Arguments& arguments) { return describeComponent(workspace, arguments); }},
        {.name = "search_docs",
         .title = "Search the documentation",
         .description = "Finds parts of the engine's manual and Lua reference that contain all given words. Use it before "
                        "writing scripts, because the Lua API belongs to this engine alone.",
         .arguments = {{"text", Type::Text, "One or a few words, such as: tilemap collision", true}},
         .run = [](const Arguments& arguments) { return searchDocs(arguments); }},
        {.name = "read_docs",
         .title = "Read the documentation",
         .description = "A page of the documentation, or a part of it. Without a page, a list of them.",
         .arguments = {{"page", Type::Text, "Such as scripting. The Lua reference is the page lua"},
                       {"heading", Type::Text, "Only the part below this heading"}},
         .run = [](const Arguments& arguments) -> Result<Reply> {
             MUTT_TRY_ASSIGN(std::string text,
                             documentation().read(arguments.text("page"), arguments.text("heading")));
             return Reply{.text = std::move(text)};
         }},
    };
}

}  // namespace mutt::kelpie
