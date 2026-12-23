#pragma once

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <vector>

#include "mutt/dalmatian/image.h"
#include "mutt/shepherd/command.h"
#include "mutt/shepherd/document.h"
#include "mutt/terrier/headless_engine.h"

namespace mutt::shepherd::test {

using corgi::GameObject;
using corgi::Keep;

// A white image of 32 by 32 pixels, which is one world unit, as the content of a PNG file.
inline std::string whiteSquare() {
    const dalmatian::Image image{{32, 32}, std::vector<std::byte>(std::size_t{32} * 32 * 4, std::byte{255})};
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    return {reinterpret_cast<const char*>(png->data()), png->size()};
}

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
    // Creates a square with a side of one unit.
    Id64 createSprite(std::string name, Vec2 position, Id64 parent = {}) {
        CommandScope edit(document, "Create");
        auto object = edit.createObject(std::move(name), parent);
        object.set("transform.position", position);
        object.addComponent("SpriteRenderer");
        object.set("SpriteRenderer.sprite", asset("res://square.png", "Texture"));
        REQUIRE(edit.commit().ok());
        return object.id();
    }
    collie::Var asset(const char* path, const char* type) const {
        return collie::AssetPointer(document.world().assets().loadUntyped({{}, path}, type, "a test"));
    }
    collie::Var reference(std::string_view name) const {
        const auto handle = find(name).handle();
        return collie::ObjectRef{handle.index, handle.generation};
    }
};

}  // namespace mutt::shepherd::test
