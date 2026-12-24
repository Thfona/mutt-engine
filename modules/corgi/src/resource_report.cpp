#include "mutt/corgi/resource_report.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <functional>
#include <unordered_map>
#include <utility>

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/prefab.h"
#include "mutt/corgi/scene.h"
#include "mutt/corgi/world.h"

namespace mutt::corgi {
namespace {

using Holders = std::unordered_map<const collie::AssetBase*, std::vector<std::string>>;

void findAssets(const collie::Var& value, const std::function<void(const collie::AssetBase&)>& found) {
    if (const auto* asset = value.get<collie::AssetPointer>()) {
        if (*asset) {
            found(**asset);
        }
    } else if (const auto* list = value.get<collie::VarList>()) {
        for (const collie::Var& item : *list) {
            findAssets(item, found);
        }
    } else if (const auto* fields = value.get<collie::VarStruct>()) {
        for (const auto& [name, item] : fields->fields) {
            findAssets(item, found);
        }
    }
}

void addProperties(const Component& component, const std::string& object, const collie::TypeInfo* type,
                   Holders& holders) {
    if (!type) {
        return;
    }
    for (const collie::Property& property : type->properties) {
        findAssets(property.get(collie::TypeInfo::pointer(component)), [&](const collie::AssetBase& asset) {
            std::string text = std::format("{}: {}.{}", object, component.type()->name, property.name);
            std::vector<std::string>& list = holders[&asset];
            if (std::ranges::find(list, text) == list.end()) {
                list.push_back(std::move(text));
            }
        });
    }
}

// What the parsed content of a file uses, roughly.
std::size_t bytesOf(const collie::Object& object);
std::size_t bytesOf(const collie::Value& value) {
    std::size_t bytes = 0;
    if (const std::string* text = value.asString()) {
        bytes = text->size();
    } else if (const collie::Array* list = value.asArray()) {
        for (const collie::Value& item : *list) {
            bytes += sizeof(item) + bytesOf(item);
        }
    } else if (const collie::Object* object = value.asObject()) {
        bytes = bytesOf(*object);
    }
    return bytes;
}
std::size_t bytesOf(const collie::Object& object) {
    std::size_t bytes = 0;
    for (const auto& [name, value] : object) {
        bytes += sizeof(name) + name.size() + sizeof(value) + bytesOf(value);
    }
    return bytes;
}

collie::Value number(std::size_t value) { return static_cast<std::int64_t>(value); }

}  // namespace

ResourceReport resourceReport(const labrador::AssetManager& assets, std::span<const ReportedWorld> worlds) {
    Holders holders;
    for (const ReportedWorld& reported : worlds) {
        reported.world->forEachComponent([&](Component& component) {
            // Components of modules that are missing hold nothing.
            if (!component.type()) {
                return;
            }
            const GameObject& object = component.gameObject();
            const std::string name = reported.name.empty() ? object.name() : reported.name + ": " + object.name();
            addProperties(component, name, component.type(), holders);
            addProperties(component, name, component.ownProperties(), holders);
            // Every object has one Transform, so this looks at each object once.
            if (const PrefabLink* link = object.prefab(); link && &component == &object.transform() && link->asset.slot()) {
                holders[link->asset.slot().get()].push_back(name + ": prefab");
            }
        });
    }

    ResourceReport report;
    for (labrador::AssetUse& use : assets.usage()) {
        ResourceReport::Asset asset{std::move(use.path), std::move(use.type), use.memory, use.references,
                                    std::move(use.neededBy)};
        if (const auto found = holders.find(use.slot); found != holders.end()) {
            asset.holders.insert(asset.holders.end(), found->second.begin(), found->second.end());
        }
        std::ranges::sort(asset.holders);
        report.total.main += asset.memory.main;
        report.total.gpu += asset.memory.gpu;
        report.assets.push_back(std::move(asset));
    }
    std::ranges::stable_sort(report.assets, [](const ResourceReport::Asset& a, const ResourceReport::Asset& b) {
        return a.memory.main + a.memory.gpu > b.memory.main + b.memory.gpu;
    });
    report.failures = assets.failures();
    return report;
}

collie::Value toValue(const ResourceReport& report) {
    collie::Array assets;
    for (const ResourceReport::Asset& asset : report.assets) {
        collie::Array holders;
        for (const std::string& holder : asset.holders) {
            holders.emplace_back(holder);
        }
        collie::Object entry;
        entry.set("path", asset.path);
        entry.set("type", asset.type);
        entry.set("mainMemory", number(asset.memory.main));
        entry.set("gpuMemory", number(asset.memory.gpu));
        entry.set("references", number(asset.references));
        entry.set("holders", std::move(holders));
        assets.emplace_back(std::move(entry));
    }
    collie::Array failures;
    for (const labrador::AssetFailure& failure : report.failures) {
        collie::Object entry;
        entry.set("path", failure.path);
        entry.set("type", failure.type);
        entry.set("reason", failure.reason);
        entry.set("requestedBy", failure.requester);
        failures.emplace_back(std::move(entry));
    }
    collie::Object result;
    result.set("format", "mutt.resources");
    result.set("version", 1);
    result.set("mainMemory", number(report.total.main));
    result.set("gpuMemory", number(report.total.gpu));
    result.set("assets", std::move(assets));
    result.set("failed", std::move(failures));
    return result;
}

labrador::AssetMemory SceneAsset::memoryUse() const { return {.main = bytesOf(file)}; }

labrador::AssetMemory PrefabAsset::memoryUse() const { return {.main = file ? bytesOf(*file) : 0}; }

}  // namespace mutt::corgi
