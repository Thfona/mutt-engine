#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/collie/migrations.h"
#include "mutt/collie/var.h"

// Types are registered once, and the registration serves the serializer, Lua, and the Inspector.
// See docs/specs/collie.md §1.

namespace mutt::collie {

class TypeRegistry;
struct TypeInfo;

// Base of every class that is used through a pointer to a base class, such as components.
class Reflected {
public:
    virtual ~Reflected() = default;
};

// --- Descriptions -----------------------------------------------------------------------------------------------

enum class Kind {
    None,  // a method that returns nothing
    Bool, Int32, Int64, Float, Double, String, Vec2, Rect, Color, Enum, Struct, Object, Component, Asset, Array,
    Shared,  // a SharedObject, which scripts receive from the engine and cannot make or save
    Callback,  // a function that the engine calls later
    Raw,   // a Value that is stored as it is
    Any,   // any Var, used by events that scripts define
    Data,  // a PlainData, which only passes between scripts and the engine
    Plain,  // a PlainValue, the same with single values
};

struct PropertyType {
    Kind kind = Kind::None;
    bool optional = false;            // may be empty
    const TypeInfo* type = nullptr;   // for Enum, Struct, Shared, and a Component that must have a certain type
    std::string assetType{};          // for Asset
    std::shared_ptr<const PropertyType> element{};  // for Array
    // For an Array that always has the same items, what each of them is, such as "Left". Empty for any other.
    std::vector<std::string> parts{};

    // For messages and the scripting reference, such as "Vec2" or "list of Component".
    std::string name() const;
};

struct Attr {
    enum class Type { Min, Max, Tooltip, ReadOnly, Transient, RenamedFrom, Label, Step, Multiline, Choices, Control };
    Type type;
    double number = 0.0;
    std::string text;

    static Attr min(double value) { return {Type::Min, value, {}}; }
    static Attr max(double value) { return {Type::Max, value, {}}; }
    static Attr tooltip(std::string text) { return {Type::Tooltip, 0.0, std::move(text)}; }
    static Attr readOnly() { return {Type::ReadOnly, 0.0, {}}; }
    static Attr transient() { return {Type::Transient, 0.0, {}}; }
    static Attr renamedFrom(std::string name) { return {Type::RenamedFrom, 0.0, std::move(name)}; }
    // For the Inspector: its name there, the change of a number per step of dragging, a large text field, and the name of
    // a list that fills a drop-down, such as "renderLayers".
    static Attr label(std::string text) { return {Type::Label, 0.0, std::move(text)}; }
    static Attr step(double value) { return {Type::Step, value, {}}; }
    static Attr multiline() { return {Type::Multiline, 0.0, {}}; }
    static Attr choices(std::string list) { return {Type::Choices, 0.0, std::move(list)}; }
    // The name of a control that the game adds to its editor. Without it, the usual control is shown.
    static Attr control(std::string name) { return {Type::Control, 0.0, std::move(name)}; }
};

// The name that people see: "maxGroundAngle" becomes "Max Ground Angle".
std::string labelFor(std::string_view name);

struct Property {
    std::string name;
    PropertyType type;
    std::optional<double> min;
    std::optional<double> max;
    std::string tooltip;
    bool readOnly = false;
    bool transient = false;
    std::vector<std::string> renamedFrom;
    std::string label;  // made from the name if none is given
    std::optional<double> step;
    bool multiline = false;
    std::string choices;
    std::string control;
    // Scripts may keep any number in their own properties. All others refuse infinite and undefined ones.
    bool anyNumber = false;
    Var defaultValue;  // empty for a read-only property

    // The object is a pointer as returned by TypeInfo::pointer.
    std::function<Var(const void*)> get;
    // Clamps to the allowed range with a warning, then calls the registered setter. A number that is not finite is an
    // error, unless there is a limit that replaces it.
    Result<void> set(void* object, Var value) const;

    std::function<Result<void>(void*, const Var&)> rawSet;
    std::function<PropertyType(const TypeRegistry&)> describe;
};

struct Parameter {
    std::string name;
    PropertyType type;
};

struct Method {
    std::string name;
    std::string description;
    std::vector<Parameter> parameters;
    // Several for a method that returns a tuple.
    std::vector<PropertyType> results;
    // The last parameter is a Callback that receives the result later. Scripts leave it out, and call the method in a
    // task, which waits.
    bool waits = false;

    // Fills in empty optional parameters and checks the number of arguments. Several results are returned as a list.
    Result<Var> call(void* object, std::vector<Var> arguments) const;
    // The same with a list that the caller can use again.
    Result<Var> callWith(void* object, std::vector<Var>& arguments) const;

    std::function<Result<Var>(void*, const std::vector<Var>&)> invoke;
    std::function<void(Method&, const TypeRegistry&)> describe;
};

// A component that another one needs on the same object.
struct Requirement {
    const TypeInfo* type = nullptr;  // this type or one based on it
    const TypeInfo* add = nullptr;   // added if there is none
    std::function<void(Requirement&, const TypeRegistry&)> describe{};
};

enum class TypeKind { Component, Struct, Enum, Event, Service, Object };

struct TypeInfo {
    std::string name;
    std::string description{};
    TypeKind kind = TypeKind::Struct;
    std::type_index cppType = typeid(void);
    const TypeInfo* base = nullptr;
    bool abstract = false;
    int executionOrder = 0;
    // Properties of the base type come first.
    std::vector<Property> properties{};
    std::vector<Method> methods{};
    std::vector<std::pair<std::string, std::int64_t>> enumerators{};

    // Components only.
    std::string category{};  // group in the list of components
    std::vector<Requirement> requirements{};
    std::function<std::unique_ptr<Reflected>()> create{};
    // Structs and events only.
    std::function<std::shared_ptr<void>()> construct{};

    bool isA(const TypeInfo& other) const;
    const Property* findProperty(std::string_view name) const;
    const Method* findMethod(std::string_view name) const;

    // Properties and methods of a component or service take this instead of the pointer itself, because a pointer to a
    // base class can differ from a pointer to the class.
    static void* pointer(Reflected& object) { return static_cast<void*>(&object); }
    static const void* pointer(const Reflected& object) { return static_cast<const void*>(&object); }
};

// --- Conversion between C++ types and Var -------------------------------------------------------------------------

Error wrongType(std::string_view expected, const Var& actual);

// Specialized for every type that a property or parameter can have. Corgi and Labrador add handles and assets.
template <class T>
struct TypeTraits;

template <class T>
concept Convertible = requires { sizeof(TypeTraits<T>); };

template <>
struct TypeTraits<bool> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Bool}; }
    static Var toVar(const TypeRegistry&, bool value) { return value; }
    static Result<bool> fromVar(const TypeRegistry&, const Var& var) {
        const bool* value = var.get<bool>();
        return value ? Result<bool>(*value) : wrongType("true or false", var);
    }
};

template <>
struct TypeTraits<std::int64_t> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Int64}; }
    static Var toVar(const TypeRegistry&, std::int64_t value) { return value; }
    static Result<std::int64_t> fromVar(const TypeRegistry&, const Var& var);
};

template <>
struct TypeTraits<std::int32_t> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Int32}; }
    static Var toVar(const TypeRegistry&, std::int32_t value) { return std::int64_t{value}; }
    static Result<std::int32_t> fromVar(const TypeRegistry&, const Var& var);
};

template <>
struct TypeTraits<double> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Double}; }
    static Var toVar(const TypeRegistry&, double value) { return value; }
    static Result<double> fromVar(const TypeRegistry&, const Var& var);
};

template <>
struct TypeTraits<float> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Float}; }
    static Var toVar(const TypeRegistry&, float value) { return static_cast<double>(value); }
    static Result<float> fromVar(const TypeRegistry& registry, const Var& var) {
        MUTT_TRY_ASSIGN(const double value, TypeTraits<double>::fromVar(registry, var));
        return static_cast<float>(value);
    }
};

template <>
struct TypeTraits<std::string> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::String}; }
    static Var toVar(const TypeRegistry&, const std::string& value) { return value; }
    static Result<std::string> fromVar(const TypeRegistry&, const Var& var) {
        const std::string* value = var.get<std::string>();
        return value ? Result<std::string>(*value) : wrongType("text", var);
    }
};

// Accepts anything, for functions that interpret the value themselves.
template <>
struct TypeTraits<Var> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Any}; }
    static Var toVar(const TypeRegistry&, const Var& value) { return value; }
    static Result<Var> fromVar(const TypeRegistry&, const Var& var) { return var; }
};

// A table of a script, copied with everything in it. It holds only bool, numbers, text, Vec2, Rect, Color, VarList, and
// VarStruct.
struct PlainData {
    Var value;
};
template <>
struct TypeTraits<PlainData> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Data}; }
    static Var toVar(const TypeRegistry&, const PlainData& data) { return data.value; }
    static Result<PlainData> fromVar(const TypeRegistry&, const Var& var) { return PlainData{var}; }
};

// Such a table, or a single value.
struct PlainValue {
    Var value;
};
template <>
struct TypeTraits<PlainValue> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Plain}; }
    static Var toVar(const TypeRegistry&, const PlainValue& plain) { return plain.value; }
    static Result<PlainValue> fromVar(const TypeRegistry&, const Var& var) { return PlainValue{var}; }
};

template <class T, Kind K>
struct ValueTypeTraits {
    static PropertyType describe(const TypeRegistry&) { return {.kind = K}; }
    static Var toVar(const TypeRegistry&, const T& value) { return value; }
    static Result<T> fromVar(const TypeRegistry& registry, const Var& var) {
        const T* value = var.get<T>();
        return value ? Result<T>(*value) : wrongType(describe(registry).name(), var);
    }
};
template <>
struct TypeTraits<Vec2> : ValueTypeTraits<Vec2, Kind::Vec2> {};
template <>
struct TypeTraits<Rect> : ValueTypeTraits<Rect, Kind::Rect> {};
template <>
struct TypeTraits<Color> : ValueTypeTraits<Color, Kind::Color> {};

template <>
struct TypeTraits<std::shared_ptr<const Value>> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Raw}; }
    static Var toVar(const TypeRegistry&, const std::shared_ptr<const Value>& value) { return value; }
    static Result<std::shared_ptr<const Value>> fromVar(const TypeRegistry&, const Var& var) {
        const auto* value = var.get<std::shared_ptr<const Value>>();
        return value ? Result<std::shared_ptr<const Value>>(*value) : wrongType("plain data", var);
    }
};

template <>
struct TypeTraits<std::shared_ptr<Callback>> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Callback}; }
    static Var toVar(const TypeRegistry&, const std::shared_ptr<Callback>& value) {
        return std::shared_ptr<Opaque>(value);
    }
    static Result<std::shared_ptr<Callback>> fromVar(const TypeRegistry&, const Var& var) {
        const auto* value = var.get<std::shared_ptr<Opaque>>();
        auto callback = value ? std::dynamic_pointer_cast<Callback>(*value) : nullptr;
        return callback ? Result<std::shared_ptr<Callback>>(std::move(callback)) : wrongType("a function", var);
    }
};

template <class T>
    requires std::is_base_of_v<Reflected, T>
struct TypeTraits<std::shared_ptr<T>> {
    static PropertyType describe(const TypeRegistry& registry);
    static Var toVar(const TypeRegistry&, const std::shared_ptr<T>& value) {
        return value ? Var(SharedObject(value)) : Var();
    }
    static Result<std::shared_ptr<T>> fromVar(const TypeRegistry& registry, const Var& var) {
        const SharedObject* value = var.get<SharedObject>();
        auto object = value ? std::dynamic_pointer_cast<T>(*value) : nullptr;
        return object ? Result<std::shared_ptr<T>>(std::move(object)) : wrongType(describe(registry).name(), var);
    }
};

template <class T>
struct TypeTraits<std::optional<T>> {
    static PropertyType describe(const TypeRegistry& registry) {
        PropertyType type = TypeTraits<T>::describe(registry);
        type.optional = true;
        return type;
    }
    static Var toVar(const TypeRegistry& registry, const std::optional<T>& value) {
        return value ? TypeTraits<T>::toVar(registry, *value) : Var();
    }
    static Result<std::optional<T>> fromVar(const TypeRegistry& registry, const Var& var) {
        if (var.isNull()) {
            return std::optional<T>();
        }
        MUTT_TRY_ASSIGN(T value, TypeTraits<T>::fromVar(registry, var));
        return std::optional<T>(std::move(value));
    }
};

template <class T>
struct TypeTraits<std::vector<T>> {
    static PropertyType describe(const TypeRegistry& registry) {
        return {.kind = Kind::Array,
                .element = std::make_shared<const PropertyType>(TypeTraits<T>::describe(registry))};
    }
    static Var toVar(const TypeRegistry& registry, const std::vector<T>& values) {
        VarList list;
        list.reserve(values.size());
        for (const T& value : values) {
            list.push_back(TypeTraits<T>::toVar(registry, value));
        }
        return list;
    }
    static Result<std::vector<T>> fromVar(const TypeRegistry& registry, const Var& var) {
        std::vector<T> values;
        // An empty Lua table has no way to say whether it is a list or a struct.
        if (const auto* fields = var.get<VarStruct>(); fields && fields->fields.empty()) {
            return values;
        }
        const VarList* list = var.get<VarList>();
        if (!list) {
            return wrongType("a list", var);
        }
        values.reserve(list->size());
        for (const Var& item : *list) {
            MUTT_TRY_ASSIGN(T value, TypeTraits<T>::fromVar(registry, item));
            values.push_back(std::move(value));
        }
        return values;
    }
};

// --- The registry ----------------------------------------------------------------------------------------------

namespace detail {

template <class T>
T* castTo(void* object) {
    if constexpr (std::is_base_of_v<Reflected, T>) {
        return static_cast<T*>(static_cast<Reflected*>(object));
    } else {
        return static_cast<T*>(object);
    }
}
template <class T>
const T* castTo(const void* object) {
    return castTo<T>(const_cast<void*>(object));
}

template <class T>
struct IsResult : std::false_type {};
template <class T>
struct IsResult<Result<T>> : std::true_type {};
template <class T>
struct IsTuple : std::false_type {};
template <class... T>
struct IsTuple<std::tuple<T...>> : std::true_type {};

template <class T>
struct Signature : Signature<decltype(&T::operator())> {};
template <class C, class R, class... A>
struct Signature<R (C::*)(A...)> {
    using Return = R;
    using Arguments = std::tuple<std::remove_cvref_t<A>...>;
};
template <class C, class R, class... A>
struct Signature<R (C::*)(A...) const> : Signature<R (C::*)(A...)> {};

// Drops the first argument, which is the object itself in a lambda.
template <class Tuple>
struct Tail;
template <class First, class... Rest>
struct Tail<std::tuple<First, Rest...>> {
    using Type = std::tuple<Rest...>;
};

// The parameters that a caller passes, which do not include the object.
template <class Function, bool = std::is_member_function_pointer_v<Function>>
struct MethodArguments : Tail<typename Signature<Function>::Arguments> {};
template <class Function>
struct MethodArguments<Function, true> {
    using Type = typename Signature<Function>::Arguments;
};

}  // namespace detail

// Adds properties and methods to a type. Returned by the functions of TypeRegistry.
template <class T>
class TypeBuilder {
public:
    TypeBuilder(TypeRegistry& registry, TypeInfo& info) : registry_(&registry), info_(&info) {}

    // A data member, or a getter without a setter, which makes the property read-only.
    template <class Member, class... A>
        requires(std::is_same_v<A, Attr> && ...)
    TypeBuilder& property(std::string name, Member member, A... attributes) {
        using M = std::remove_cvref_t<std::invoke_result_t<Member, const T&>>;
        if constexpr (std::is_member_object_pointer_v<Member>) {
            return add<M>(std::move(name), member,
                          [member](T& object, M value) { object.*member = std::move(value); }, attributes...);
        } else {
            return add<M>(std::move(name), member, [](T&, M) {}, attributes..., Attr::readOnly());
        }
    }

    // A getter and a setter. The setter returns nothing or a Result<void>.
    template <class Getter, class Setter, class... A>
        requires(!std::is_same_v<Setter, Attr> && (std::is_same_v<A, Attr> && ...))
    TypeBuilder& property(std::string name, Getter getter, Setter setter, A... attributes) {
        using M = std::remove_cvref_t<std::invoke_result_t<Getter, const T&>>;
        return add<M>(std::move(name), getter, setter, attributes...);
    }

    // A member function, or a function object whose first parameter is T&. Trailing parameters may be std::optional.
    // The result can be a value, a tuple for several results, a Result of either, or nothing.
    template <class Function>
    TypeBuilder& method(std::string name, Function function, std::initializer_list<const char*> parameters,
                        std::string description);

    // One whose last parameter is a std::shared_ptr<Callback>, which is called once in a later frame with the Result.
    // See Method::waits.
    template <class Result_, class Function>
    TypeBuilder& waitMethod(std::string name, Function function, std::initializer_list<const char*> parameters,
                            std::string description);

    // The base type must be registered already. Its properties and methods are inherited.
    template <class Base>
    TypeBuilder& base();

    TypeBuilder& value(std::string name, T value)
        requires std::is_enum_v<T>
    {
        info_->enumerators.emplace_back(std::move(name), static_cast<std::int64_t>(value));
        return *this;
    }

    // Lower runs first within a phase. The default is 0.
    TypeBuilder& executionOrder(int order) {
        info_->executionOrder = order;
        return *this;
    }

    TypeBuilder& category(std::string name) {
        info_->category = std::move(name);
        return *this;
    }

    // Adding this component adds the other one first if it is missing. If Required cannot be created itself, Added names
    // a type to add. The types may be registered later.
    template <class Required, class Added = Required>
    TypeBuilder& requires_();

    TypeBuilder& description(std::string text) {
        info_->description = std::move(text);
        return *this;
    }

private:
    template <class M, class Getter, class Setter, class... A>
    TypeBuilder& add(std::string name, Getter getter, Setter setter, const A&... attributes);

    TypeRegistry* registry_;
    TypeInfo* info_;
};

class TypeRegistry {
public:
    TypeRegistry() = default;
    TypeRegistry(const TypeRegistry&) = delete;
    TypeRegistry& operator=(const TypeRegistry&) = delete;

    // Can be attached to a GameObject, saved, and used from Lua.
    template <class T>
        requires std::is_base_of_v<Reflected, T>
    TypeBuilder<T> component(std::string name) {
        TypeInfo& info = add(std::move(name), TypeKind::Component, typeid(T));
        if constexpr (std::is_abstract_v<T> || !std::is_default_constructible_v<T>) {
            info.abstract = true;
        } else {
            info.create = [] { return std::unique_ptr<Reflected>(std::make_unique<T>()); };
        }
        return {*this, info};
    }
    // A value type, such as a raycast hit.
    template <class T>
    TypeBuilder<T> struct_(std::string name) {
        return addStruct<T>(std::move(name), TypeKind::Struct);
    }
    // Can be sent through the event system.
    template <class T>
    TypeBuilder<T> event(std::string name) {
        return addStruct<T>(std::move(name), TypeKind::Event);
    }
    // Saved by name, not number.
    template <class T>
        requires std::is_enum_v<T>
    TypeBuilder<T> enum_(std::string name) {
        return {*this, add(std::move(name), TypeKind::Enum, typeid(T))};
    }
    // One object per world, available to Lua as a global.
    template <class T>
        requires std::is_base_of_v<Reflected, T>
    TypeBuilder<T> service(std::string name) {
        return {*this, add(std::move(name), TypeKind::Service, typeid(T))};
    }

    // GameObject, and types that are passed around as a std::shared_ptr, such as a load that is going on.
    template <class T>
        requires std::is_base_of_v<Reflected, T>
    TypeBuilder<T> object(std::string name) {
        return {*this, add(std::move(name), TypeKind::Object, typeid(T))};
    }

    // Ends registration. Reports duplicate names and types that are used but not registered. The registry is
    // read-only afterwards.
    Result<void> finish();
    bool isFinished() const { return finished_; }

    // Components, services, structs, and enums share one namespace. Events have their own.
    const TypeInfo* findByName(std::string_view name) const;
    const TypeInfo* findEvent(std::string_view name) const;
    const TypeInfo* find(std::type_index type) const;
    template <class T>
    const TypeInfo* find() const {
        return find(std::type_index(typeid(T)));
    }
    // In registration order.
    const std::vector<std::unique_ptr<TypeInfo>>& types() const { return types_; }

    // Conversions of files from older versions. Modules add theirs while they register their types.
    Migrations& migrations() { return migrations_; }
    const Migrations& migrations() const { return migrations_; }

    // Records a problem that finish() will report.
    void addProblem(std::string text) { problems_.push_back(std::move(text)); }

private:
    TypeInfo& add(std::string name, TypeKind kind, std::type_index type);

    template <class T>
    TypeBuilder<T> addStruct(std::string name, TypeKind kind) {
        TypeInfo& info = add(std::move(name), kind, typeid(T));
        info.construct = [] { return std::shared_ptr<void>(std::make_shared<T>()); };
        return {*this, info};
    }

    void checkRequirements();

    std::vector<std::unique_ptr<TypeInfo>> types_;
    std::unordered_map<std::type_index, TypeInfo*> byType_;
    std::unordered_map<std::string, TypeInfo*> byName_;
    std::unordered_map<std::string, TypeInfo*> events_;
    std::vector<std::string> problems_;
    Migrations migrations_;
    bool finished_ = false;
};

template <class T>
    requires std::is_base_of_v<Reflected, T>
PropertyType TypeTraits<std::shared_ptr<T>>::describe(const TypeRegistry& registry) {
    return {.kind = Kind::Shared, .type = registry.find<T>()};
}

// Reads every registered field of a struct or event.
VarStruct structToVar(const TypeInfo& type, const void* object);
// Fields that are missing keep their value, and unknown fields are an error.
Result<void> structFromVar(const TypeInfo& type, void* object, const Var& var);

// Registered enums and structs.
template <class T>
    requires std::is_enum_v<T>
struct TypeTraits<T> {
    static PropertyType describe(const TypeRegistry& registry) {
        return {.kind = Kind::Enum, .type = registry.find<T>()};
    }
    static Var toVar(const TypeRegistry& registry, T value) {
        if (const TypeInfo* type = registry.find<T>()) {
            for (const auto& [name, number] : type->enumerators) {
                if (number == static_cast<std::int64_t>(value)) {
                    return name;
                }
            }
        }
        return {};
    }
    static Result<T> fromVar(const TypeRegistry& registry, const Var& var) {
        const TypeInfo* type = registry.find<T>();
        std::string choices;
        if (type) {
            const std::string* text = var.get<std::string>();
            for (const auto& [name, number] : type->enumerators) {
                if (text && *text == name) {
                    return static_cast<T>(number);
                }
                choices += (choices.empty() ? "\"" : ", \"") + name + "\"";
            }
        }
        const std::string* text = var.get<std::string>();
        return Error(ErrorCode::InvalidArgument, "expected one of " + choices + ", but got " +
                                                     (text ? "\"" + *text + "\"" : std::string(var.typeName())));
    }
};

template <class T>
    requires(std::is_class_v<T> && std::is_default_constructible_v<T> && !std::is_base_of_v<Reflected, T> &&
             !std::is_same_v<T, Var>)
struct TypeTraits<T> {
    static PropertyType describe(const TypeRegistry& registry) {
        return {.kind = Kind::Struct, .type = registry.find<T>()};
    }
    static Var toVar(const TypeRegistry& registry, const T& value) {
        const TypeInfo* type = registry.find<T>();
        MUTT_ASSERT_MSG(type, "the struct is not registered");
        return structToVar(*type, &value);
    }
    static Result<T> fromVar(const TypeRegistry& registry, const Var& var) {
        const TypeInfo* type = registry.find<T>();
        MUTT_ASSERT_MSG(type, "the struct is not registered");
        T value;
        MUTT_TRY(structFromVar(*type, &value, var));
        return value;
    }
};

// --- Implementation of TypeBuilder ------------------------------------------------------------------------------

template <class T>
template <class M, class Getter, class Setter, class... A>
TypeBuilder<T>& TypeBuilder<T>::add(std::string name, Getter getter, Setter setter, const A&... attributes) {
    Property property;
    property.name = std::move(name);
    const TypeRegistry* registry = registry_;
    property.describe = [](const TypeRegistry& r) { return TypeTraits<M>::describe(r); };
    property.get = [registry, getter](const void* object) {
        return TypeTraits<M>::toVar(*registry, std::invoke(getter, *detail::castTo<T>(object)));
    };
    property.rawSet = [registry, setter](void* object, const Var& var) -> Result<void> {
        MUTT_TRY_ASSIGN(M value, TypeTraits<M>::fromVar(*registry, var));
        if constexpr (detail::IsResult<std::remove_cvref_t<std::invoke_result_t<Setter, T&, M>>>::value) {
            return std::invoke(setter, *detail::castTo<T>(object), std::move(value));
        } else {
            std::invoke(setter, *detail::castTo<T>(object), std::move(value));
            return {};
        }
    };
    for (const Attr& attribute : std::initializer_list<Attr>{attributes...}) {
        switch (attribute.type) {
            case Attr::Type::Min: property.min = attribute.number; break;
            case Attr::Type::Max: property.max = attribute.number; break;
            case Attr::Type::Tooltip: property.tooltip = attribute.text; break;
            case Attr::Type::ReadOnly: property.readOnly = true; break;
            case Attr::Type::Transient: property.transient = true; break;
            case Attr::Type::RenamedFrom: property.renamedFrom.push_back(attribute.text); break;
            case Attr::Type::Label: property.label = attribute.text; break;
            case Attr::Type::Step: property.step = attribute.number; break;
            case Attr::Type::Multiline: property.multiline = true; break;
            case Attr::Type::Choices: property.choices = attribute.text; break;
            case Attr::Type::Control: property.control = attribute.text; break;
        }
    }
    if (property.label.empty()) {
        property.label = labelFor(property.name);
    }
    if (info_->findProperty(property.name)) {
        registry_->addProblem(info_->name + " has two properties called " + property.name);
    }
    info_->properties.push_back(std::move(property));
    return *this;
}

namespace detail {

template <class R>
std::vector<PropertyType> describeResults(const TypeRegistry& registry) {
    if constexpr (std::is_void_v<R>) {
        return {};
    } else if constexpr (IsResult<R>::value) {
        return describeResults<typename R::ValueType>(registry);
    } else if constexpr (IsTuple<R>::value) {
        return []<class... V>(std::type_identity<std::tuple<V...>>, const TypeRegistry& r) {
            return std::vector<PropertyType>{TypeTraits<V>::describe(r)...};
        }(std::type_identity<R>{}, registry);
    } else {
        return {TypeTraits<R>::describe(registry)};
    }
}

template <class R>
Result<Var> resultToVar(const TypeRegistry& registry, R&& result) {
    using Plain = std::remove_cvref_t<R>;
    if constexpr (IsResult<Plain>::value) {
        if (!result.ok()) {
            return std::move(result).error();
        }
        if constexpr (std::is_void_v<typename Plain::ValueType>) {
            return Var();
        } else {
            return resultToVar(registry, std::move(result).value());
        }
    } else if constexpr (IsTuple<Plain>::value) {
        return std::apply(
            [&]<class... V>(const V&... values) {
                return Var(VarList{TypeTraits<std::remove_cvref_t<V>>::toVar(registry, values)...});
            },
            result);
    } else {
        return TypeTraits<Plain>::toVar(registry, result);
    }
}

template <class T, class Function, class Arguments, std::size_t... I>
Result<Var> invokeMethod(const TypeRegistry& registry, const Function& function, void* object,
                         [[maybe_unused]] const std::vector<Var>& arguments, std::index_sequence<I...>) {
    std::tuple<Result<std::tuple_element_t<I, Arguments>>...> values{
        TypeTraits<std::tuple_element_t<I, Arguments>>::fromVar(registry, arguments[I])...};
    std::optional<std::pair<std::size_t, Error>> failure;
    ((!failure && !std::get<I>(values).ok()
          ? static_cast<void>(failure.emplace(I, std::move(std::get<I>(values)).error()))
          : static_cast<void>(0)),
     ...);
    if (failure) {
        return std::move(failure->second).withContext("argument " + std::to_string(failure->first + 1));
    }
    using R = std::invoke_result_t<const Function&, T&, std::tuple_element_t<I, Arguments>...>;
    if constexpr (std::is_void_v<R>) {
        std::invoke(function, *castTo<T>(object), std::move(std::get<I>(values)).value()...);
        return Var();
    } else {
        return resultToVar(registry,
                           std::invoke(function, *castTo<T>(object), std::move(std::get<I>(values)).value()...));
    }
}

}  // namespace detail

template <class T>
template <class Function>
TypeBuilder<T>& TypeBuilder<T>::method(std::string name, Function function,
                                       std::initializer_list<const char*> parameters, std::string description) {
    using Signature = detail::Signature<Function>;
    using ArgumentTuple = typename detail::MethodArguments<Function>::Type;
    constexpr std::size_t count = std::tuple_size_v<ArgumentTuple>;

    Method method;
    method.name = std::move(name);
    method.description = std::move(description);
    for (const char* parameter : parameters) {
        method.parameters.push_back({parameter, {}});
    }
    if (method.parameters.size() != count) {
        registry_->addProblem(info_->name + "." + method.name + " has the wrong number of parameter names");
        method.parameters.resize(count);
    }
    method.describe = [](Method& target, const TypeRegistry& registry) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((target.parameters[I].type = TypeTraits<std::tuple_element_t<I, ArgumentTuple>>::describe(registry)), ...);
        }(std::make_index_sequence<count>{});
        target.results = detail::describeResults<std::remove_cvref_t<typename Signature::Return>>(registry);
    };
    const TypeRegistry* registry = registry_;
    method.invoke = [registry, function](void* object, const std::vector<Var>& arguments) {
        return detail::invokeMethod<T, Function, ArgumentTuple>(*registry, function, object, arguments,
                                                                std::make_index_sequence<count>{});
    };
    if (info_->findMethod(method.name) || info_->findProperty(method.name)) {
        registry_->addProblem(info_->name + " has two members called " + method.name);
    }
    info_->methods.push_back(std::move(method));
    return *this;
}

template <class T>
template <class Result_, class Function>
TypeBuilder<T>& TypeBuilder<T>::waitMethod(std::string name, Function function,
                                           std::initializer_list<const char*> parameters, std::string description) {
    method(std::move(name), function, parameters, std::move(description));
    Method& added = info_->methods.back();
    added.waits = true;
    added.describe = [describe = std::move(added.describe)](Method& target, const TypeRegistry& registry) {
        describe(target, registry);
        target.results = {TypeTraits<Result_>::describe(registry)};
    };
    return *this;
}

template <class T>
template <class Required, class Added>
TypeBuilder<T>& TypeBuilder<T>::requires_() {
    static_assert(std::is_base_of_v<Required, Added>);
    Requirement requirement;
    requirement.describe = [](Requirement& target, const TypeRegistry& registry) {
        target.type = registry.find<Required>();
        target.add = registry.find<Added>();
    };
    info_->requirements.push_back(std::move(requirement));
    return *this;
}

template <class T>
template <class Base>
TypeBuilder<T>& TypeBuilder<T>::base() {
    static_assert(std::is_base_of_v<Base, T>);
    const TypeInfo* base = registry_->find<Base>();
    if (!base) {
        registry_->addProblem(info_->name + " was registered before its base type");
        return *this;
    }
    info_->base = base;
    if (info_->category.empty()) {
        info_->category = base->category;
    }
    info_->properties.insert(info_->properties.begin(), base->properties.begin(), base->properties.end());
    info_->methods.insert(info_->methods.begin(), base->methods.begin(), base->methods.end());
    info_->requirements.insert(info_->requirements.begin(), base->requirements.begin(), base->requirements.end());
    return *this;
}

}  // namespace mutt::collie
