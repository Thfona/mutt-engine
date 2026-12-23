#include <algorithm>

#include "mutt/beagle/log.h"
#include "mutt/corgi/scene_edit.h"
#include "mutt/husky/script_service.h"
#include "runtime.h"

// Loads scripts again after their files have changed. See docs/specs/husky.md §6.2.

namespace mutt::husky {
namespace {

corgi::ObjectState stateOf(const corgi::GameObject& object, collie::Object data) {
    corgi::ObjectState state{.data = std::move(data)};
    const auto siblings = object.parent() ? object.parent()->children() : object.scene().roots();
    const auto it = std::ranges::find(siblings, &object, &std::unique_ptr<corgi::GameObject>::get);
    state.index = static_cast<std::size_t>(it - siblings.begin());
    state.parent = object.parent() ? object.parent()->fileId() : Id64{};
    return state;
}

}  // namespace

bool ScriptService::reload(std::span<const std::string> paths) { return runtime_->reload(paths); }

void ScriptService::setTimeLimit(std::chrono::milliseconds limit) { runtime_->setTimeLimit(limit); }

std::set<std::string> Runtime::usersOf(std::span<const std::string> paths) const {
    std::set<std::string> found;
    for (const std::string& path : paths) {
        if (files_.contains(path)) {
            found.insert(path);
        }
    }
    for (bool changed = !found.empty(); changed;) {
        changed = false;
        for (const auto& [path, file] : files_) {
            const bool uses = std::ranges::any_of(file.uses, [&](const std::string& used) { return found.contains(used); });
            changed = (uses && found.insert(path).second) || changed;
        }
    }
    return found;
}

bool Runtime::replaceFiles(const std::set<std::string>& paths) {
    std::map<std::string, File> oldFiles;
    std::map<std::string, std::shared_ptr<const ScriptClass>> oldClasses;
    for (const std::string& path : paths) {
        oldFiles.insert(files_.extract(path));
        oldClasses.insert(classes_.extract(path));
    }
    newEvents_.emplace();
    bool allLoaded = true;
    bool keepOld = false;
    // A file or script that did not load before cannot get worse, so it does not hold back the others.
    for (const auto& [path, old] : oldFiles) {
        const bool loaded = run([&](lua_State* L) {
            if (const auto it = files_.find(path); it == files_.end() || it->second.state != File::State::Failed) {
                pushFile(L, path);
            }
        });
        const auto it = files_.find(path);
        const bool failed = !loaded || it == files_.end() || it->second.state != File::State::Done;
        allLoaded = allLoaded && !failed;
        keepOld = keepOld || (failed && old.state == File::State::Done);
    }
    for (const auto& [path, old] : oldClasses) {
        // Its file has been reported already if it failed.
        if (files_.at(path).state == File::State::Done && !classFor(path)) {
            allLoaded = false;
            keepOld = keepOld || old != nullptr;
        } else if (files_.at(path).state != File::State::Done) {
            classes_[path] = nullptr;
        }
    }
    const auto events = std::exchange(newEvents_, std::nullopt);
    if (keepOld) {
        for (auto& [path, file] : oldFiles) {
            files_.insert_or_assign(path, std::move(file));
        }
        for (auto& [path, type] : oldClasses) {
            classes_.insert_or_assign(path, std::move(type));
        }
        MUTT_LOG_WARN("script", "the old version of the scripts is still used");
        return false;
    }
    for (const auto& [name, fields] : *events) {
        world_.eventDispatcher().redefine(name, fields);
    }
    return allLoaded;
}

bool Runtime::reload(std::span<const std::string> paths) {
    MUTT_ASSERT_MAIN_THREAD();
    MUTT_ASSERT_MSG(callDepth_ == 0, "scripts can only be loaded again between frames");
    const std::set<std::string> affected = usersOf(paths);
    if (affected.empty()) {
        return true;
    }
    if (!isDeclaring()) {
        const auto before = classes_;
        const bool loaded = replaceFiles(affected);
        if (classes_ != before) {
            restartScripts(affected);
        }
        return loaded;
    }

    // Written the way a file has them, values that no longer fit are kept, and earlier ones can fit again.
    std::vector<Script*> scripts;
    std::vector<corgi::ObjectChange> changes;
    std::set<const corgi::GameObject*> objects;
    const auto visit = [&](corgi::Component& component) {
        auto* script = dynamic_cast<Script*>(&component);
        if (!script || !affected.contains(script->script().path())) {
            return;
        }
        scripts.push_back(script);
        const corgi::GameObject& object = script->gameObject();
        if (!objects.insert(&object).second) {
            return;
        }
        if (auto data = corgi::writeObject(object)) {
            changes.push_back({object.fileId(), stateOf(object, std::move(data).value())});
        } else {
            MUTT_LOG_ERROR("script", "\"{}\" cannot take over the new version of its script: {}", object.name(),
                           data.error().text());
        }
    };
    world_.forEachComponent(visit);
    const bool loaded = replaceFiles(affected);
    for (Script* script : scripts) {
        script->values_.clear();
    }
    if (const auto result = corgi::applyChanges(world_.scene(), changes); !result) {
        MUTT_LOG_ERROR("script", "the properties of scripts could not be restored: {}", result.error().text());
    }
    return loaded;
}

void Runtime::restartScripts(const std::set<std::string>& paths) {
    std::vector<corgi::Component*> scripts;
    world_.forEachComponent([&](corgi::Component& component) {
        const auto* script = dynamic_cast<const Script*>(&component);
        if (script && !script->isDestroyed() && paths.contains(script->script().path())) {
            scripts.push_back(&component);
        }
    });
    world_.restart(scripts, [&](corgi::Component& component) {
        auto& script = static_cast<Script&>(component);
        if (script.instance_) {
            script.keepLiveValues();
            forgetInstance(*script.instance_);
            script.instance_.reset();
        }
        const ScriptClass* type = script.scriptClass();
        if (!type) {
            return;
        }
        // Setting them again applies new limits. A value that no longer fits gives way to the default.
        const auto values = std::exchange(script.values_, {});
        for (const collie::Property& property : type->own.properties) {
            if (const auto it = values.find(property.name); it != values.end()) {
                static_cast<void>(property.set(collie::TypeInfo::pointer(component), it->second));
            }
        }
        component.gameObject().addRequirements(type->requirements);
    });
}

}  // namespace mutt::husky
