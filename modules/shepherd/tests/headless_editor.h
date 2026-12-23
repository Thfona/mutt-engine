#pragma once

#include <catch2/catch_test_macros.hpp>
#include <string>

#include "mutt/shepherd/command.h"
#include "mutt/shepherd/document.h"
#include "mutt/terrier/headless_engine.h"

namespace mutt::shepherd::test {

using corgi::GameObject;
using corgi::Keep;

// A project in a temporary folder, with an editor that has no window. See docs/specs/shepherd.md §10.
struct HeadlessEditor {
    terrier::HeadlessEngine engine;
    Document document{engine.engine()};

    explicit HeadlessEditor(terrier::HeadlessOptions options = {}, HistoryLimits limits = {})
        : engine(std::move(options)), document(engine.engine(), limits) {}

    // What would be saved now.
    std::string text() const {
        const auto result = document.text();
        REQUIRE(result.ok());
        return *result;
    }
    GameObject& find(std::string_view name) const {
        GameObject* object = document.scene().find(name);
        REQUIRE(object);
        return *object;
    }
    Id64 id(std::string_view name) const { return find(name).fileId(); }
    Id64 component(std::string_view name, std::string_view type) const {
        const auto* component = find(name).getComponent(*document.world().registry().findByName(type));
        REQUIRE(component);
        return component->fileId();
    }
    // Creates an object at the top level.
    Id64 create(std::string name) {
        CommandScope edit(document, "Create");
        const Id64 created = edit.createObject(std::move(name)).id();
        REQUIRE(edit.commit().ok());
        return created;
    }
    collie::Var reference(std::string_view name) const {
        const auto handle = find(name).handle();
        return collie::ObjectRef{handle.index, handle.generation};
    }
};

}  // namespace mutt::shepherd::test
