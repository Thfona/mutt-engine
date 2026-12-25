#include "mutt/kelpie/workspace.h"

#include <algorithm>
#include <format>
#include <utility>

#include "mutt/labrador/virtual_path.h"
#include "running_game.h"

namespace mutt::kelpie {
namespace {

using corgi::GameObject;

constexpr std::size_t maximumLines = 40;

}  // namespace

std::string userFolderOf(const WorkspaceOptions& options) {
    return newfoundland::joinPath(options.folder, ".mutt-cache/assistant");
}

Workspace::Workspace(WorkspaceOptions options)
    : options_(std::move(options)), platform_(newfoundland::createNullPlatform()) {}

Workspace::~Workspace() = default;

Result<void> Workspace::update() {
    const std::string file = newfoundland::joinPath(options_.folder, "project.mutt");
    const auto stamp = files().stamp(file);
    if (engine_ && stamp && stamp == projectStamp_) {
        engine_->assets().refresh();
        return {};
    }
    engine_.reset();
    problems_.clear();
    projectStamp_ = stamp;
    const LogWatch log;
    if (auto started = start(); !started) {
        engine_.reset();
        std::string text = std::move(started).error().withContext("the project could not be opened").text();
        for (const std::string& line : log.lines()) {
            text += "\n" + line;
        }
        return Error(ErrorCode::InvalidData, std::move(text));
    }
    problems_ = log.lines();
    return {};
}

Result<void> Workspace::start() {
    EngineOptions options;
    MUTT_TRY_ASSIGN(options.project, loadProject(files(), options_.folder));
    if (options_.withoutGpu) {
        gpuProblem_ = "the graphics card is not used";
    } else if (!gpu_ && gpuProblem_.empty()) {
        if (auto created = dalmatian::createOffscreenGpuDevice({.backend = options_.gpu})) {
            gpu_ = std::move(created).value();
        } else {
            gpuProblem_ = created.error().text();
        }
    }
    options.gpu = gpu_.get();
    options.userFolder = userFolderOf(options_);
    options.scriptTimeLimit = options_.scriptTimeLimit;
    MUTT_TRY(files().createFolder(options.userFolder));
    options.indexSource = options_.readOnly ? labrador::IndexSource::View : labrador::IndexSource::Inside;
    if (options_.modules) {
        options.modules = options_.modules();
    }
    MUTT_TRY_ASSIGN(engine_, Engine::create(*platform_, std::move(options)));
    return {};
}

Result<dalmatian::GpuDevice*> Workspace::gpu() const {
    if (!gpu_) {
        return Error(ErrorCode::Unavailable, "pictures are not possible here: " + gpuProblem_);
    }
    return gpu_.get();
}

Result<RunningGame*> Workspace::game(const std::string& name) const {
    if (!game_ || game_->name() != name) {
        return Error(ErrorCode::NotFound, game_ ? std::format("{} does not run any more. {} does", name, game_->name())
                                                : "no game runs. Start one with start_game");
    }
    return game_.get();
}

void Workspace::setGame(std::unique_ptr<RunningGame> game) { game_ = std::move(game); }

void Workspace::endGame() { game_.reset(); }

Result<std::string> Workspace::realPath(const std::string& path) const {
    MUTT_TRY_ASSIGN(const labrador::VirtualPath parsed, labrador::parseVirtualPath(path));
    if (parsed.root != labrador::Root::Res) {
        return Error(ErrorCode::InvalidArgument, path + " is not in the project, whose paths start with res://");
    }
    if (parsed.relative.starts_with('.') || parsed.relative.find("/.") != std::string::npos) {
        return Error(ErrorCode::InvalidArgument, path + " is hidden, and does not belong to the game");
    }
    std::string real = newfoundland::joinPath(options_.folder, parsed.relative);
    if (!files().isInside(real, options_.folder)) {
        return Error(ErrorCode::InvalidArgument, path + " leads out of the project through a link");
    }
    return real;
}

Result<std::string> Workspace::readText(const std::string& path) {
    MUTT_TRY_ASSIGN(const std::string file, realPath(path));
    if (!files().isFile(file)) {
        return Error(ErrorCode::NotFound, path + " does not exist");
    }
    MUTT_TRY_ASSIGN(std::string text, files().readText(file));
    if (text.find('\0') != std::string::npos || !collie::write(collie::Value(text)).ok()) {
        return Error(ErrorCode::Unsupported, path + " is not a text file");
    }
    known_.insert_or_assign(path, text);
    return text;
}

Result<std::string> Workspace::textToChange(const std::string& path) const {
    MUTT_TRY_ASSIGN(const std::string file, realPath(path));
    if (!files().isFile(file)) {
        return Error(ErrorCode::NotFound, path + " does not exist");
    }
    MUTT_TRY_ASSIGN(std::string text, files().readText(file));
    const auto known = known_.find(path);
    if (known != known_.end() && known->second != text) {
        return Error(ErrorCode::Unavailable,
                     path + " was changed by another program since you read it. Nothing was done. Read it again first");
    }
    return text;
}

Result<std::unique_ptr<shepherd::SceneObjects>> Workspace::open(const std::string& path) {
    const bool isPrefab = path.ends_with(".prefab");
    if (!isPrefab && !path.ends_with(".scene")) {
        return Error(ErrorCode::InvalidArgument, path + " is neither a scene nor a prefab");
    }
    MUTT_TRY_ASSIGN(const std::string text, readText(path));
    auto scene = std::make_unique<shepherd::SceneObjects>(engine_->createWorld(corgi::WorldMode::Edit));
    MUTT_TRY(isPrefab ? scene->world().loadPrefabText(text, path) : scene->world().loadSceneText(text, path));
    return scene;
}

std::string pathOf(const GameObject& object) {
    std::string path = object.name();
    for (const GameObject* parent = object.parent(); parent; parent = parent->parent()) {
        path = parent->name() + "/" + path;
    }
    return path;
}

Result<GameObject*> findObject(const shepherd::SceneObjects& scene, const std::string& name) {
    if (const auto id = Id64::parse(name)) {
        if (GameObject* object = scene.find(*id)) {
            return object;
        }
    }
    std::vector<GameObject*> exact;
    std::vector<GameObject*> ending;
    for (const auto& part : scene.world().scenes()) {
        for (const auto& root : part->roots()) {
            corgi::forEachInTree(*root, [&](GameObject& object) {
                const std::string path = pathOf(object);
                if (path == name) {
                    exact.push_back(&object);
                } else if (path.ends_with("/" + name)) {
                    ending.push_back(&object);
                }
            });
        }
    }
    const std::vector<GameObject*>& found = exact.empty() ? ending : exact;
    if (found.empty()) {
        return Error(ErrorCode::NotFound, std::format("there is no object \"{}\"", name));
    }
    if (found.size() > 1) {
        std::string list;
        for (std::size_t i = 0; i < std::min<std::size_t>(found.size(), 10); ++i) {
            list += std::format("\n{} {}", found[i]->fileId().toString(), pathOf(*found[i]));
        }
        return Error(ErrorCode::InvalidArgument,
                     std::format("{} objects are called \"{}\". Use the ID of one of them:{}", found.size(), name, list));
    }
    return found.front();
}

LogWatch::LogWatch(Kind kind) : kind_(kind), sink_(std::make_shared<beagle::MemorySink>()) {
    // An answer has every problem in full, also if the one before had it too.
    beagle::logger().forgetRepeated();
    beagle::logger().addSink(sink_);
}

LogWatch::~LogWatch() { beagle::logger().removeSink(sink_.get()); }

std::vector<std::string> LogWatch::lines() const {
    std::vector<std::string> lines;
    std::size_t left = 0;
    for (const beagle::LogMessage& message : sink_->messages()) {
        const bool isProblem = message.severity >= beagle::Severity::Warning;
        if (kind_ == Kind::Problems ? !isProblem : isProblem || message.category != "script") {
            continue;
        }
        std::string line = message.text;
        if (isProblem) {
            line = (message.severity == beagle::Severity::Error ? "error: " : "warning: ") + line;
            if (std::ranges::find(lines, line) != lines.end()) {
                continue;
            }
        }
        if (lines.size() < maximumLines) {
            lines.push_back(std::move(line));
        } else {
            ++left;
        }
    }
    if (left > 0) {
        lines.push_back(std::format("and {} more", left));
    }
    return lines;
}

}  // namespace mutt::kelpie
