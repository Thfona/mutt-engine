#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <typeindex>
#include <utility>

#include "mutt/collie/registry.h"

// What the C++ code of a game can add to its own copy of the editor. See docs/specs/shepherd.md §9.3.

namespace mutt::shepherd {

// The value that a control shows. The control does not change it itself. It says what the new value is, and the editor
// makes the change on every selected object, as one command.
class PropertyEdit {
public:
    PropertyEdit(const collie::TypeRegistry& registry, const collie::Property& property, const collie::Var& value,
                 bool mixed)
        : registry_(registry), property_(property), value_(value), mixed_(mixed) {}

    // The range, the tooltip, and what else was registered.
    const collie::Property& property() const { return property_; }
    // Whether several objects are selected whose values differ. The value is then the one of the last object.
    bool isMixed() const { return mixed_; }
    const collie::Var& value() const { return value_; }
    // T{} if the property has another type.
    template <class T>
    T get() const {
        auto value = collie::TypeTraits<T>::fromVar(registry_, value_);
        return value ? std::move(value).value() : T{};
    }

    void set(collie::Var value) { result_ = std::move(value); }
    template <class T>
        requires(!std::is_same_v<T, collie::Var>)
    void set(const T& value) {
        set(collie::TypeTraits<T>::toVar(registry_, value));
    }
    const std::optional<collie::Var>& result() const { return result_; }

private:
    const collie::TypeRegistry& registry_;
    const collie::Property& property_;
    const collie::Var& value_;
    bool mixed_;
    std::optional<collie::Var> result_{};
};

// Draws a property with Dear ImGui. Called in every frame in which the property is visible. ImGui::CalcItemWidth() is the
// width that it should have.
using PropertyControl = std::function<void(PropertyEdit&)>;

// Controls that take the place of the usual ones. A later one replaces an earlier one.
class PropertyControls {
public:
    // For every property of a registered struct or enum, also in lists and in other structs.
    template <class T>
    void add(PropertyControl control) {
        byType_.insert_or_assign(std::type_index(typeid(T)), std::move(control));
    }
    // For properties with Attr::control(name).
    void add(std::string name, PropertyControl control) { byName_.insert_or_assign(std::move(name), std::move(control)); }

    // The name goes before the type. nullptr if the usual control is used.
    const PropertyControl* find(const collie::Property& property, const collie::PropertyType& type) const;

private:
    std::map<std::string, PropertyControl, std::less<>> byName_;
    std::map<std::type_index, PropertyControl> byType_;
};

// The part of a game's module that only the editor has. It belongs in a library of its own, which mutt_add_game gets as
// one of its EDITOR_MODULES.
class EditorModule {
public:
    virtual ~EditorModule() = default;
    // Called whenever a project is opened.
    virtual void registerControls(PropertyControls&) {}
};

}  // namespace mutt::shepherd

// Tells mutt_add_game how to create the editor module of a game, like MUTT_GAME_MODULE.
#define MUTT_GAME_EDITOR_MODULE(library, Type)                                       \
    std::unique_ptr<::mutt::shepherd::EditorModule> mutt_create_editor_##library();  \
    std::unique_ptr<::mutt::shepherd::EditorModule> mutt_create_editor_##library() { \
        return std::make_unique<Type>();                                             \
    }                                                                                \
    static_assert(true, "a semicolon follows")
