#include "mutt/shepherd/asset_commands.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <map>
#include <set>
#include <unordered_set>

#include "mutt/beagle/log.h"
#include "mutt/collie/serialize.h"
#include "mutt/dalmatian/shader.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/shepherd/asset_data.h"
#include "mutt/shepherd/project_files.h"

namespace mutt::shepherd {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using newfoundland::joinPath;

constexpr std::string_view root = "res://";
constexpr std::string_view trash = ".mutt-cache/trash";
constexpr const char* projectFile = "project.mutt";

// "sprites/hero.png" for res://sprites/hero.png.
std::string relative(std::string_view path) {
    return std::string(path.starts_with(root) ? path.substr(root.size()) : path);
}

const newfoundland::FileSystem& filesOf(const Document& document) { return document.engine().assets().files(); }
std::string fullPath(const Document& document, std::string_view path) {
    return joinPath(document.engine().project().folder, relative(path));
}
bool exists(const Document& document, std::string_view path) {
    const std::string full = fullPath(document, path);
    return filesOf(document).isFile(full) || filesOf(document).isFolder(full);
}

// A new folder in the trash, as a path in the project.
std::string newTrashFolder() { return joinPath(trash, newTrashName()); }

std::string withExtension(std::string name, std::string_view extension) {
    return labrador::extensionOf(name) == extension ? name : name + std::string(extension);
}

// "Move hero.png" or "Move 3 files".
std::string commandName(std::string_view verb, std::span<const std::string> paths) {
    return paths.size() == 1 ? std::format("{} {}", verb, nameOf(paths.front()))
                             : std::format("{} {} files", verb, paths.size());
}

// Without those that are inside another one of them.
std::vector<std::string> outermost(std::span<const std::string> paths) {
    std::vector<std::string> result;
    for (const std::string& path : paths) {
        const bool inside = std::ranges::any_of(
            paths, [&](const std::string& other) { return other != path && isIn(path, other); });
        if (!inside && std::ranges::find(result, path) == result.end()) {
            result.push_back(path);
        }
    }
    return result;
}

// Every asset that is one of these or in one of these.
std::vector<const labrador::AssetEntry*> assetsIn(const Document& document, std::span<const std::string> paths) {
    std::vector<const labrador::AssetEntry*> result;
    for (const auto& [path, entry] : document.engine().assets().index().entries()) {
        if (std::ranges::any_of(paths, [&](const std::string& other) { return isIn(path, other); })) {
            result.push_back(&entry);
        }
    }
    return result;
}

// --- References in files ---

struct Targets {
    std::unordered_set<std::string> ids;
    std::unordered_set<std::string> paths;
    std::vector<std::string> modules;  // scripts as require() calls them, in quotes
};

struct Found {
    bool any = false;
    bool byPathOnly = false;  // without a known ID, so that it breaks when the asset moves
};

void search(const Value& value, const Targets& targets, const labrador::AssetIndex& index, Found& found) {
    if (const std::string* text = value.asString()) {
        if (targets.paths.contains(*text)) {
            found.any = found.byPathOnly = true;
        }
    } else if (const Array* list = value.asArray()) {
        for (const Value& item : *list) {
            search(item, targets, index, found);
        }
    } else if (const Object* object = value.asObject()) {
        const Value* asset = object->find("$asset");
        const std::string* id = asset ? asset->asString() : nullptr;
        const auto parsed = id ? Id128::parse(*id) : std::nullopt;
        if (parsed && index.find(*parsed)) {
            found.any = found.any || targets.ids.contains(*id);
            return;  // the path beside it is only a hint
        }
        for (const auto& entry : *object) {
            search(entry.second, targets, index, found);
        }
    }
}

bool isPathCharacter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
           c == '/' || c == '.';
}

bool codeContains(std::string_view code, const Targets& targets) {
    if (std::ranges::any_of(targets.modules, [&](const std::string& module) {
            return code.find(module) != std::string_view::npos;
        })) {
        return true;
    }
    return std::ranges::any_of(targets.paths, [&](const std::string& path) {
        for (auto at = code.find(path); at != std::string_view::npos; at = code.find(path, at + 1)) {
            const std::size_t end = at + path.size();
            if (end == code.size() || !isPathCharacter(code[end])) {
                return true;
            }
        }
        return false;
    });
}

Targets targetsOf(std::span<const labrador::AssetEntry* const> assets) {
    Targets targets;
    for (const labrador::AssetEntry* entry : assets) {
        targets.paths.insert(entry->path);
        if (entry->path.ends_with(".lua")) {
            std::string module = relative(entry->path);
            module.resize(module.size() - std::string_view(".lua").size());
            std::ranges::replace(module, '/', '.');
            targets.modules.push_back('"' + module + '"');
            targets.modules.push_back('\'' + module + '\'');
        }
        if (entry->id) {
            targets.ids.insert(entry->id.toString());
        }
    }
    return targets;
}

bool isShader(const std::string& path) { return path.ends_with(".hlsl") || path.ends_with(".hlsli"); }

Found searchText(const std::string& path, const std::string& text, const Targets& targets,
                 const labrador::AssetIndex& index) {
    Found found;
    if (path.ends_with(".lua")) {
        found.any = codeContains(text, targets);
    } else if (isShader(path)) {
        found.any = std::ranges::any_of(dalmatian::shaderIncludes(text), [&](const std::string& name) {
            return targets.paths.contains(dalmatian::includedPath(path, name));
        });
    } else if (const auto data = collie::parse(text)) {
        search(*data, targets, index, found);
    }
    return found;
}

// Only the person who wrote it changes code.
bool isCode(const std::string& path) { return path.ends_with(".lua") || isShader(path); }

// Assets that are text and can refer to others.
bool canRefer(const std::string& path) {
    constexpr std::string_view kinds[] = {".scene", ".prefab", ".tileset", ".anim", ".states",
                                           ".material", ".lua", ".hlsl", ".hlsli"};
    return std::ranges::find(kinds, labrador::extensionOf(path)) != std::end(kinds);
}

// Whether its import settings do. Those of a font name others.
bool settingsRefer(const labrador::AssetEntry& entry) {
    return !collie::findAssetReferences(entry.settings).empty();
}

// --- Commands ---

// Moves everything at once, and keeps references alive that name a path without an ID.
Result<std::vector<std::string>> relocate(Document& document, std::string name, std::vector<FileMove> moves) {
    const newfoundland::FileSystem& files = filesOf(document);
    const labrador::AssetIndex& index = document.engine().assets().index();
    std::vector<std::string> paths;
    const auto newPath = [&](const std::string& path) {
        for (const FileMove& move : moves) {
            const std::string from = std::string(root) + move.from;
            if (isIn(path, from)) {
                return std::string(root) + move.to + path.substr(from.size());
            }
        }
        return path;
    };
    for (const FileMove& move : moves) {
        paths.push_back(std::string(root) + move.from);
    }
    const auto assets = assetsIn(document, paths);
    const Targets targets = targetsOf(assets);

    Command command;
    std::vector<std::string> code;
    // As text, so that the rest of a file that was written by hand stays as it is.
    const auto withNewPaths = [&](std::string text) {
        for (const labrador::AssetEntry* asset : assets) {
            const std::string old = '"' + asset->path + '"';
            const std::string replacement = '"' + newPath(asset->path) + '"';
            for (auto at = text.find(old); at != std::string::npos; at = text.find(old, at + replacement.size())) {
                text.replace(at, old.size(), replacement);
            }
        }
        return text;
    };
    const auto follow = [&](const std::string& path, const std::string& newName) {
        const auto text = files.readText(fullPath(document, path));
        if (text && searchText(path, *text, targets, index).byPathOnly) {
            if (std::string changed = withNewPaths(*text); changed != *text) {
                command.texts.push_back({relative(newName), *text, std::move(changed)});
            }
        }
    };
    const auto breaks = [&](const std::string& path, const std::string& text) {
        if (!isShader(path)) {
            return searchText(path, text, targets, index).any;
        }
        // The names are relative, so it also matters whether the shader itself moves.
        return std::ranges::any_of(dalmatian::shaderIncludes(text), [&](const std::string& name) {
            const std::string file = dalmatian::includedPath(path, name);
            return index.find(file) && newPath(file) != dalmatian::includedPath(newPath(path), name);
        });
    };
    for (const auto& [path, entry] : index.entries()) {
        if (settingsRefer(entry)) {
            follow(path + ".meta", newPath(path) + ".meta");
        }
        if (!canRefer(path)) {
            continue;
        }
        if (!isCode(path)) {
            follow(path, newPath(path));
        } else if (const auto text = files.readText(fullPath(document, path)); text && breaks(path, *text)) {
            code.push_back(newPath(path));
        }
    }
    MUTT_TRY_ASSIGN(const std::string before, files.readText(fullPath(document, projectFile)));
    std::string after = searchText(projectFile, before, targets, index).byPathOnly ? withNewPaths(before) : before;
    const std::string& start = document.engine().project().startScene;
    if (const std::string moved = newPath(start); moved != start) {
        MUTT_TRY_ASSIGN(Object project, collie::parseFile(after, "mutt.project", projectVersion));
        project.set("startScene", moved);
        MUTT_TRY_ASSIGN(after, collie::write(std::move(project)));
    }
    if (after != before) {
        command.texts.push_back({projectFile, before, std::move(after)});
    }
    command.name = std::move(name);
    command.moves = std::move(moves);
    MUTT_TRY(document.changeFiles(std::move(command)));
    return code;
}

}  // namespace

Result<Command> stageFile(const Document& document, const std::string& path, std::string_view text) {
    MUTT_TRY(checkFileName(nameOf(path)));
    if (exists(document, path)) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already something called {}", path));
    }
    const std::string staged = joinPath(newTrashFolder(), nameOf(path));
    MUTT_TRY(filesOf(document).createFolder(fullPath(document, folderOf(staged))));
    MUTT_TRY(filesOf(document).writeAtomic(fullPath(document, staged), text));
    Command command{.name = "Create " + nameOf(path)};
    command.moves.push_back({staged, relative(path)});
    return command;
}

namespace {

// Makes a file or folder in the trash, and moves it from there to its place.
Result<std::string> create(Document& document, const std::string& folder, const std::string& name,
                           const std::string* content) {
    MUTT_TRY(checkFileName(name));
    const std::string path = pathIn(folder, name);
    if (content) {
        MUTT_TRY_ASSIGN(Command file, stageFile(document, path, *content));
        MUTT_TRY(document.changeFiles(std::move(file)));
        return path;
    }
    if (exists(document, path)) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already something called {}", path));
    }
    const std::string staged = joinPath(newTrashFolder(), name);
    MUTT_TRY(filesOf(document).createFolder(fullPath(document, staged)));
    Command command{.name = "Create " + name};
    command.moves.push_back({staged, relative(path)});
    MUTT_TRY(document.changeFiles(std::move(command)));
    return path;
}

Result<std::string> createFile(Document& document, const std::string& folder, const std::string& name, Object data) {
    MUTT_TRY_ASSIGN(const std::string text, collie::write(std::move(data)));
    return create(document, folder, name, &text);
}

// The size of an image, and what refers to it in a file.
struct Picture {
    Value reference;
    dalmatian::PixelSize size;
};
Result<Picture> findPicture(Document& document, const std::string& path, dalmatian::PixelSize part) {
    labrador::AssetManager& assets = document.engine().assets();
    const labrador::AssetEntry* entry = assets.index().find(path);
    if (!entry || assets.typeOf(path) != dalmatian::Texture::assetTypeName) {
        return Error(ErrorCode::NotFound, "choose an image");
    }
    if (part.width < 1 || part.height < 1) {
        return Error(ErrorCode::InvalidArgument, "the size must be at least 1 x 1 pixels");
    }
    Object reference;
    if (entry->id) {
        reference.set("$asset", entry->id.toString());
    }
    reference.set("path", entry->path);
    const auto texture = assets.load<dalmatian::Texture>(path, "the editor");
    if (!texture.slot() || !texture.slot()->isLoaded()) {
        return Error(ErrorCode::InvalidData, path + " could not be loaded");
    }
    if (texture->size().width < part.width || texture->size().height < part.height) {
        return Error(ErrorCode::InvalidArgument,
                     std::format("the image has only {} x {} pixels", texture->size().width, texture->size().height));
    }
    return Picture{std::move(reference), texture->size()};
}

}  // namespace

// --- Paths ---

std::string newTrashName() {
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch());
    return std::format("{}-{}", now.count(), Id64::random().toString());
}

std::string nameOf(std::string_view path) {
    const std::string inside = relative(path);
    const auto slash = inside.rfind('/');
    return slash == std::string::npos ? inside : inside.substr(slash + 1);
}

std::string folderOf(std::string_view path) {
    const std::string_view start = path.starts_with(root) ? root : std::string_view();
    const std::string inside = relative(path);
    const auto slash = inside.rfind('/');
    return std::string(start) + (slash == std::string::npos ? std::string() : inside.substr(0, slash));
}

std::string pathIn(std::string_view folder, std::string_view name) {
    const std::string inside = relative(folder);
    return std::string(root) + (inside.empty() ? std::string(name) : joinPath(inside, name));
}

bool isIn(std::string_view path, std::string_view folder) {
    return folder == root ? path.starts_with(root)
                          : path == folder || (path.starts_with(folder) && path[folder.size()] == '/');
}

Result<void> checkFileName(std::string_view name) {
    const auto refuse = [&](std::string_view reason) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" cannot be used as a name, because {}", name, reason));
    };
    if (name.empty()) {
        return Error(ErrorCode::InvalidArgument, "enter a name");
    }
    if (name.front() == '.') {
        return refuse("files that start with a dot are hidden");
    }
    if (name.back() == '.' || name.back() == ' ' || name.front() == ' ') {
        return refuse("it starts or ends with a space or a dot");
    }
    const bool special = std::ranges::any_of(name, [](char c) {
        return static_cast<unsigned char>(c) < 32 || std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos;
    });
    if (special) {
        return refuse("it contains a character that some systems do not allow");
    }
    if (name.ends_with(".meta")) {
        return refuse("the editor keeps its own data in .meta files");
    }
    // Names of devices on Windows, with any extension.
    std::string stem(name.substr(0, name.find('.')));
    std::ranges::transform(stem, stem.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; });
    const bool numbered = stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) &&
                          stem[3] >= '1' && stem[3] <= '9';
    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || numbered) {
        return refuse("Windows reserves it");
    }
    return {};
}

std::vector<std::string> findUses(const Document& document, std::span<const std::string> paths) {
    const labrador::AssetIndex& index = document.engine().assets().index();
    const auto assets = assetsIn(document, paths);
    Targets targets = targetsOf(assets);
    for (const std::string& path : paths) {
        if (!exists(document, path)) {
            targets.paths.insert(path);
        }
    }
    std::vector<std::string> users;
    if (targets.paths.empty()) {
        return users;
    }
    const auto openText = document.sceneText();
    if (document.scenePath().empty() && openText && searchText("", *openText, targets, index).any) {
        users.emplace_back();
    }
    const auto project = filesOf(document).readText(fullPath(document, projectFile));
    if (targets.paths.contains(document.engine().project().startScene) ||
        (project && searchText(projectFile, *project, targets, index).any)) {
        users.push_back(std::string(root) + projectFile);
    }
    for (const auto& [path, entry] : index.entries()) {
        if (targets.paths.contains(path)) {
            continue;
        }
        if (Found found; settingsRefer(entry)) {
            search(Value(entry.settings), targets, index, found);
            if (found.any) {
                users.push_back(path);
            }
        }
        if (!canRefer(path)) {
            continue;
        }
        const auto open = document.openText(path);
        const auto text = open ? Result<std::string>(*open) : filesOf(document).readText(fullPath(document, path));
        if (text && searchText(path, *text, targets, index).any) {
            users.push_back(path);
        }
    }
    std::ranges::sort(users);
    return users;
}

std::vector<MissingAsset> findMissing(const Document& document) {
    const labrador::AssetIndex& index = document.engine().assets().index();
    std::vector<MissingAsset> missing;
    const auto check = [&](const auto& self, const Value& value, const std::string& user) -> void {
        if (const Array* list = value.asArray()) {
            for (const Value& item : *list) {
                self(self, item, user);
            }
        } else if (const Object* object = value.asObject()) {
            const Value* path = object->find("path");
            const bool named = object->size() == 1 && path && path->asString() && path->asString()->starts_with(root);
            if (const auto reference = collie::readAssetReference(value);
                reference && (named || object->contains("$asset"))) {
                const bool found = (reference->id && index.find(reference->id)) || index.find(reference->path) ||
                                   reference->path.starts_with("engine://");
                const MissingAsset entry{reference->path.empty() ? reference->id.toString() : reference->path, user};
                if (!found && std::ranges::find(missing, entry) == missing.end()) {
                    missing.push_back(entry);
                }
                return;
            }
            for (const auto& item : *object) {
                self(self, item.second, user);
            }
        }
    };
    const auto project = filesOf(document).readText(fullPath(document, projectFile));
    if (const auto data = project ? collie::parse(*project) : Result<Value>(project.error())) {
        check(check, *data, std::string(root) + projectFile);
    }
    for (const auto& [path, entry] : index.entries()) {
        check(check, Value(entry.settings), path);
        if (!canRefer(path) || isCode(path)) {
            continue;
        }
        const auto text = filesOf(document).readText(fullPath(document, path));
        if (const auto data = text ? collie::parse(*text) : Result<Value>(text.error())) {
            check(check, *data, path);
        }
    }
    return missing;
}

// --- Moving and deleting ---

Result<std::vector<std::string>> moveAssets(Document& document, std::span<const std::string> paths,
                                            const std::string& folder) {
    if (!filesOf(document).isFolder(fullPath(document, folder))) {
        return Error(ErrorCode::NotFound, std::format("there is no folder {}", folder));
    }
    std::vector<FileMove> moves;
    std::vector<std::string> moved;
    for (const std::string& path : outermost(paths)) {
        const std::string target = pathIn(folder, nameOf(path));
        if (target == path) {
            continue;  // it is there already
        }
        if (isIn(folder, path)) {
            return Error(ErrorCode::InvalidArgument, std::format("{} cannot be moved into itself", path));
        }
        moves.push_back({relative(path), relative(target)});
        moved.push_back(path);
    }
    if (moves.empty()) {
        return std::vector<std::string>();
    }
    return relocate(document, commandName("Move", moved), std::move(moves));
}

Result<std::vector<std::string>> renameAsset(Document& document, const std::string& path, std::string name) {
    if (!filesOf(document).isFolder(fullPath(document, path))) {
        const std::string extension = labrador::extensionOf(path);
        const std::string wanted = labrador::extensionOf(name);
        if (wanted != extension && document.engine().assets().canLoad(name)) {
            return Error(ErrorCode::InvalidArgument,
                         std::format("{} is a {} file, and renaming does not change that", nameOf(path), extension));
        }
        name = withExtension(std::move(name), extension);
    }
    MUTT_TRY(checkFileName(name));
    const std::string target = pathIn(folderOf(path), name);
    if (target == path) {
        return std::vector<std::string>();
    }
    std::vector<FileMove> moves;
    moves.push_back({relative(path), relative(target)});
    return relocate(document, "Rename " + nameOf(path), std::move(moves));
}

Result<void> deleteAssets(Document& document, std::span<const std::string> paths) {
    const std::vector<std::string> deleted = outermost(paths);
    Command command{.name = commandName("Delete", deleted)};
    const std::string target = newTrashFolder();
    for (const std::string& path : deleted) {
        if (path == root || path == std::string(root) + projectFile) {
            return Error(ErrorCode::InvalidArgument, "the project itself cannot be deleted");
        }
        for (const std::string& open : {document.scenePath(), document.path()}) {
            if (isIn(open, path)) {
                return Error(ErrorCode::Unavailable,
                             std::format("{} is open. Open another file before deleting it", open));
            }
        }
        command.moves.push_back({relative(path), joinPath(target, relative(path))});
    }
    return document.changeFiles(std::move(command));
}

void emptyTrash(const newfoundland::FileSystem& files, const std::string& projectFolder, std::int64_t now) {
    constexpr std::int64_t limit = std::int64_t{30} * 24 * 60 * 60;
    const std::string folder = joinPath(projectFolder, trash);
    const auto entries = files.isFolder(folder) ? files.list(folder) : std::vector<newfoundland::FolderEntry>();
    if (!entries) {
        MUTT_LOG_WARN("shepherd", "{}", entries.error().text());
        return;
    }
    for (const newfoundland::FolderEntry& entry : *entries) {
        std::int64_t time = 0;
        const char* end = entry.name.data() + entry.name.size();
        const auto read = std::from_chars(entry.name.data(), end, time);
        // Anything else was not put there by the editor.
        if (!entry.isFolder || read.ec != std::errc() || read.ptr == end || *read.ptr != '-' || now - time <= limit) {
            continue;
        }
        if (const auto removed = files.removeAll(joinPath(folder, entry.name)); !removed) {
            MUTT_LOG_WARN("shepherd", "the trash could not be emptied: {}", removed.error().text());
        }
    }
}

// --- Creating ---

Result<std::string> createFolder(Document& document, const std::string& folder, const std::string& name) {
    return create(document, folder, name, nullptr);
}

Result<std::string> createScene(Document& document, const std::string& folder, std::string name) {
    return createFile(document, folder, withExtension(std::move(name), ".scene"), sceneWithCamera());
}

Result<std::string> createScript(Document& document, const std::string& folder, std::string name) {
    name = withExtension(std::move(name), ".lua");
    // "player_walk.lua" becomes PlayerWalk.
    std::string table;
    bool upper = true;
    for (const char c : name.substr(0, name.rfind('.'))) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (letter || (c >= '0' && c <= '9' && !table.empty())) {
            table += upper && c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
            upper = false;
        } else {
            upper = true;
        }
    }
    if (table.empty()) {
        table = "Script";
    }
    const std::string text = std::format(R"(local {0} = {{}}

-- Called once, before the first update.
function {0}:OnStart()
end

-- Called in every frame. dt is the time since the last one, in seconds.
function {0}:OnUpdate(dt)
end

return {0}
)",
                                         table);
    return create(document, folder, name, &text);
}

Result<std::string> createTileset(Document& document, const std::string& folder, std::string name,
                                  const std::string& image, dalmatian::PixelSize tile) {
    MUTT_TRY_ASSIGN(Picture picture, findPicture(document, image, tile));
    Object file = collie::makeFile("mutt.tileset", 1);
    file.set("texture", std::move(picture.reference));
    file.set("tileSize", Array{tile.width, tile.height});
    file.set("tiles", Object());
    return createFile(document, folder, withExtension(std::move(name), ".tileset"), std::move(file));
}

Result<std::string> createClip(Document& document, const std::string& folder, std::string name,
                               const std::string& image, dalmatian::PixelSize frame) {
    MUTT_TRY_ASSIGN(Picture picture, findPicture(document, image, frame));
    Array frames;
    for (const Rect& region : cutImage(picture.size, frame)) {
        Object item;
        item.set("region", Array{static_cast<int>(region.x), static_cast<int>(region.y), frame.width, frame.height});
        item.set("duration", 0.1);
        frames.emplace_back(std::move(item));
    }
    Object file = collie::makeFile("mutt.anim", 1);
    file.set("texture", std::move(picture.reference));
    file.set("loop", true);
    file.set("frames", std::move(frames));
    return createFile(document, folder, withExtension(std::move(name), ".anim"), std::move(file));
}

Result<std::string> createStates(Document& document, const std::string& folder, std::string name,
                                 const std::string& clip) {
    if (document.engine().assets().typeOf(clip) != poodle::Clip::assetTypeName) {
        return Error(ErrorCode::InvalidArgument, "choose the clip of the first state");
    }
    MUTT_TRY_ASSIGN(const collie::AssetReference reference, referenceTo(document, clip));
    Object clipEntry;
    clipEntry.set("$asset", reference.id.toString());
    clipEntry.set("path", reference.path);
    Object state;
    state.set("clip", std::move(clipEntry));
    const std::string file = clip.substr(clip.rfind('/') + 1);
    const std::string stateName = file.substr(0, file.rfind('.'));
    Object states;
    states.set(stateName, std::move(state));
    Object content = collie::makeFile("mutt.states", 1);
    content.set("parameters", Object());
    content.set("start", stateName);
    content.set("states", std::move(states));
    content.set("transitions", Array());
    return createFile(document, folder, withExtension(std::move(name), ".states"), std::move(content));
}

Result<std::string> createShader(Document& document, const std::string& folder, std::string name,
                                 dalmatian::ShaderKind kind) {
    const std::string text = kind == dalmatian::ShaderKind::Sprite ? R"(#include "mutt/sprite.hlsli"

// Materials set these.
float4 color;
float amount;

// Returns the colour of one pixel, with premultiplied alpha.
float4 shade(Sprite sprite) {
    float4 image = sampleSprite(sprite.uv) * sprite.tint;
    return lerp(image, color * image.a, amount);
}
)"
                                                                   : R"(#include "mutt/screen.hlsli"

// Materials set these.
float4 color;
float amount;

// Returns the colour of one pixel. uv is its position in the picture, from 0 to 1.
float4 shade(float2 uv) {
    return lerp(sampleScreen(uv), color, amount);
}
)";
    return create(document, folder, withExtension(std::move(name), ".hlsl"), &text);
}

Result<std::string> createStrings(Document& document, const std::string& folder, std::string name) {
    Object content = collie::makeFile("mutt.strings", 1);
    content.set("strings", Object());
    return createFile(document, folder, withExtension(std::move(name), ".strings"), std::move(content));
}

Result<std::string> createMaterial(Document& document, const std::string& folder, std::string name,
                                   const std::string& shader) {
    if (document.engine().assets().typeOf(shader) != dalmatian::Shader::assetTypeName) {
        return Error(ErrorCode::InvalidArgument, "choose a shader");
    }
    MUTT_TRY_ASSIGN(const collie::AssetReference reference, referenceTo(document, shader));
    Object entry;
    entry.set("$asset", reference.id.toString());
    entry.set("path", reference.path);
    Object content = collie::makeFile("mutt.material", 1);
    content.set("shader", std::move(entry));
    return createFile(document, folder, withExtension(std::move(name), ".material"), std::move(content));
}

Result<Imported> importFiles(Document& document, std::span<const std::string> outside, const std::string& folder) {
    const newfoundland::FileSystem& files = filesOf(document);
    Imported result;
    Command command;
    const std::string staging = newTrashFolder();
    std::vector<std::string> names;
    for (const std::string& file : outside) {
        const std::string original = file.substr(file.rfind('/') + 1);
        const bool isFolder = files.isFolder(file);
        if (!isFolder && !document.engine().assets().canLoad(original)) {
            result.skipped.push_back(original);
            continue;
        }
        MUTT_TRY(checkFileName(original));
        const std::string extension = isFolder ? "" : original.substr(original.rfind('.'));
        const std::string stem = original.substr(0, original.size() - extension.size());
        std::string name = original;
        for (int number = 2; exists(document, pathIn(folder, name)) || std::ranges::find(names, name) != names.end();
             ++number) {
            name = std::format("{} {}{}", stem, number, extension);
        }
        names.push_back(name);
        const std::string staged = joinPath(staging, name);
        MUTT_TRY(files.createFolder(fullPath(document, staging)));
        MUTT_TRY(files.copy(file, fullPath(document, staged)));
        const std::string path = pathIn(folder, name);
        command.moves.push_back({staged, relative(path)});
        result.paths.push_back(path);
    }
    command.name = commandName("Import", result.paths);
    MUTT_TRY(document.changeFiles(std::move(command)));
    return result;
}

// --- Settings ---

Result<void> changeSettings(Document& document, const std::string& path, Object settings) {
    const labrador::AssetEntry* entry = document.engine().assets().index().find(path);
    if (!entry || !entry->id) {
        return Error(ErrorCode::NotFound, "there is no asset " + path + " that can have settings");
    }
    const std::string meta = relative(path) + ".meta";
    MUTT_TRY_ASSIGN(const std::string before, filesOf(document).readText(fullPath(document, meta)));
    labrador::AssetEntry changed = *entry;
    changed.settings = std::move(settings);
    if (changed == *entry) {
        return {};
    }
    Command command{.name = "Change " + nameOf(path)};
    command.texts.push_back({meta, before, labrador::metaText(changed)});
    return document.changeFiles(std::move(command));
}

}  // namespace mutt::shepherd
