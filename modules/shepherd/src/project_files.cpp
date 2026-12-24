#include "mutt/shepherd/project_files.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "mutt/basenji/id.h"
#include "mutt/beagle/log.h"
#include "mutt/collie/value.h"
#include "mutt/corgi/scene.h"
#include "mutt/engine/project.h"

namespace mutt::shepherd {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using newfoundland::FileSystem;
using newfoundland::joinPath;

constexpr const char* recentFile = "recent-projects.json";
constexpr const char* recentFormat = "mutt.recent-projects";
constexpr const char* stateFormat = "mutt.editor-state";
constexpr int version = 1;

std::string text(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    return value && value->asString() ? *value->asString() : std::string();
}
void read(const Object& object, std::string_view key, bool& target) {
    if (const Value* value = object.find(key); value && value->asBool()) {
        target = *value->asBool();
    }
}
void read(const Object& object, std::string_view key, float& target, bool positive) {
    if (const Value* value = object.find(key); value && value->isNumber()) {
        const auto number = static_cast<float>(value->number());
        if (std::isfinite(number) && (!positive || number > 0.0f)) {
            target = number;
        }
    }
}

std::string statePath(const std::string& projectFolder) { return joinPath(projectFolder, ".mutt-cache/editor.json"); }

}  // namespace

Object sceneWithCamera() {
    Object component;
    component.set("id", Id64::random().toString());
    component.set("type", "Camera");
    component.set("properties", Object());
    Object camera;
    camera.set("id", Id64::random().toString());
    camera.set("name", "Camera");
    camera.set("components", Array{std::move(component)});
    Object scene = collie::makeFile("mutt.scene", corgi::sceneVersion);
    scene.set("objects", Array{std::move(camera)});
    return scene;
}

Result<void> createProject(const FileSystem& files, const std::string& folder, const std::string& name) {
    if (name.find_first_not_of(' ') == std::string::npos) {
        return Error(ErrorCode::InvalidArgument, "the project needs a name");
    }
    if (folder.empty()) {
        return Error(ErrorCode::InvalidArgument, "the project needs a folder");
    }
    if (files.isFile(folder)) {
        return Error(ErrorCode::AlreadyExists, "\"" + folder + "\" is a file");
    }
    if (files.isFolder(folder)) {
        MUTT_TRY_ASSIGN(const auto entries, files.list(folder));
        if (!entries.empty()) {
            return Error(ErrorCode::AlreadyExists, "the folder \"" + folder + "\" is not empty");
        }
    }
    MUTT_TRY(files.createFolder(joinPath(folder, "scenes")));
    MUTT_TRY(files.createFolder(joinPath(folder, "scripts")));
    MUTT_TRY_ASSIGN(const std::string scene, collie::write(sceneWithCamera()));
    MUTT_TRY(files.writeAtomic(joinPath(folder, "scenes/main.scene"), std::string_view(scene)));
    MUTT_TRY(files.writeAtomic(joinPath(folder, ".gitignore"), std::string_view(".mutt-cache/\n")));

    Object project = collie::makeFile("mutt.project", projectVersion);
    project.set("name", name);
    project.set("startScene", "res://scenes/main.scene");
    project.set("sections", Object());
    MUTT_TRY_ASSIGN(const std::string content, collie::write(std::move(project)));
    // Last, so that a folder with this file is always complete.
    return files.writeAtomic(joinPath(folder, "project.mutt"), std::string_view(content));
}

void RecentProjects::load(const FileSystem& files, const std::string& userFolder) {
    list_.clear();
    const std::string path = joinPath(userFolder, recentFile);
    if (!files.isFile(path)) {
        return;
    }
    const auto content = files.readText(path);
    const auto file = content ? collie::parseFile(*content, recentFormat, version) : Result<Object>(content.error());
    if (!file) {
        MUTT_LOG_WARN("shepherd", "the list of recent projects could not be read: {}", file.error().text());
        return;
    }
    const Value* projects = file->find("projects");
    if (!projects || !projects->asArray()) {
        return;
    }
    for (const Value& item : *projects->asArray()) {
        const Object* entry = item.asObject();
        if (entry && !text(*entry, "folder").empty() && list_.size() < limit) {
            list_.push_back({text(*entry, "name"), text(*entry, "folder")});
        }
    }
}

Result<void> RecentProjects::save(const FileSystem& files, const std::string& userFolder) const {
    Array projects;
    for (const RecentProject& project : list_) {
        Object entry;
        entry.set("name", project.name);
        entry.set("folder", project.folder);
        projects.emplace_back(std::move(entry));
    }
    Object file = collie::makeFile(recentFormat, version);
    file.set("projects", std::move(projects));
    MUTT_TRY_ASSIGN(const std::string content, collie::write(std::move(file)));
    return files.writeAtomic(joinPath(userFolder, recentFile), std::string_view(content));
}

void RecentProjects::add(RecentProject project) {
    remove(project.folder);
    list_.insert(list_.begin(), std::move(project));
    if (list_.size() > limit) {
        list_.pop_back();
    }
}

void RecentProjects::remove(const std::string& folder) {
    std::erase_if(list_, [&](const RecentProject& project) { return project.folder == folder; });
}

ProjectState loadProjectState(const FileSystem& files, const std::string& projectFolder) {
    ProjectState state;
    const std::string path = statePath(projectFolder);
    if (!files.isFile(path)) {
        return state;
    }
    const auto content = files.readText(path);
    const auto file = content ? collie::parseFile(*content, stateFormat, version) : Result<Object>(content.error());
    if (!file) {
        MUTT_LOG_WARN("shepherd", "the editor's state of this project could not be read: {}", file.error().text());
        return state;
    }
    state.scene = text(*file, "scene");
    read(*file, "viewX", state.viewPosition.x, false);
    read(*file, "viewY", state.viewPosition.y, false);
    read(*file, "viewHeight", state.viewHeight, true);
    read(*file, "showGrid", state.showGrid);
    read(*file, "showIcons", state.showIcons);
    read(*file, "showColliders", state.showColliders);
    read(*file, "showLighting", state.showLighting);
    state.axes = text(*file, "axes") == "object" ? HandleAxes::Object : HandleAxes::World;
    state.gameSize = text(*file, "gameSize");
    state.exportFolder = text(*file, "exportFolder");
    read(*file, "snap", state.snap.enabled);
    read(*file, "snapGrid", state.snap.grid, true);
    read(*file, "snapRotation", state.snap.rotation, true);
    read(*file, "snapScale", state.snap.scale, true);
    read(*file, "snapCanvas", state.snap.canvas, true);
    return state;
}

Result<void> saveProjectState(const FileSystem& files, const std::string& projectFolder, const ProjectState& state) {
    Object file = collie::makeFile(stateFormat, version);
    file.set("scene", state.scene);
    file.set("viewX", state.viewPosition.x);
    file.set("viewY", state.viewPosition.y);
    file.set("viewHeight", state.viewHeight);
    file.set("showGrid", state.showGrid);
    file.set("showIcons", state.showIcons);
    file.set("showColliders", state.showColliders);
    file.set("showLighting", state.showLighting);
    file.set("axes", state.axes == HandleAxes::Object ? "object" : "world");
    file.set("gameSize", state.gameSize);
    if (!state.exportFolder.empty()) {
        file.set("exportFolder", state.exportFolder);
    }
    file.set("snap", state.snap.enabled);
    file.set("snapGrid", state.snap.grid);
    file.set("snapRotation", state.snap.rotation);
    file.set("snapScale", state.snap.scale);
    file.set("snapCanvas", state.snap.canvas);
    MUTT_TRY_ASSIGN(const std::string content, collie::write(std::move(file)));
    MUTT_TRY(files.createFolder(joinPath(projectFolder, ".mutt-cache")));
    return files.writeAtomic(statePath(projectFolder), std::string_view(content));
}

Result<std::string> saveCapture(const FileSystem& files, const std::string& projectFolder,
                                const beagle::ProfileCapture& capture) {
    const std::string folder = joinPath(projectFolder, ".mutt-cache/captures");
    MUTT_TRY(files.createFolder(folder));
    std::string path;
    for (int number = 1; path.empty() || files.isFile(path); ++number) {
        path = joinPath(folder, std::format("capture-{}.json", number));
    }
    MUTT_TRY(files.writeAtomic(path, std::string_view(beagle::chromeTrace(capture))));
    return path;
}

Result<std::unique_ptr<newfoundland::FileLock>> lockProject(const FileSystem& files, const std::string& projectFolder) {
    MUTT_TRY(files.createFolder(joinPath(projectFolder, ".mutt-cache")));
    return files.lock(joinPath(projectFolder, ".mutt-cache/editor.lock"));
}

}  // namespace mutt::shepherd
