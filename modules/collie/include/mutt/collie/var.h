#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "mutt/basenji/id.h"
#include "mutt/basenji/math.h"
#include "mutt/collie/value.h"

namespace mutt::collie {

// Refers to a GameObject or component without knowing its type. Corgi converts between these and its handles.
struct ObjectRef {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    friend bool operator==(ObjectRef, ObjectRef) = default;
};
struct ComponentRef {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    friend bool operator==(ComponentRef, ComponentRef) = default;
};

// What Collie needs to know about an asset. Labrador derives from it.
class AssetBase {
public:
    virtual ~AssetBase() = default;
    virtual const Id128& id() const = 0;
    virtual const std::string& path() const = 0;
};
using AssetPointer = std::shared_ptr<AssetBase>;

class Reflected;
// An object of a registered type that several owners keep alive, such as a load that is going on.
using SharedObject = std::shared_ptr<Reflected>;

// Something only its creator understands, such as a Lua table passed through an event.
class Opaque {
public:
    virtual ~Opaque() = default;
};

struct Var;
using VarList = std::vector<Var>;

// A function of a script, given to the engine to be called later.
class Callback : public Opaque {
public:
    // The function receives the component first, which is a script, and then the arguments. Without a component, it
    // receives only the arguments, and is not called if the script that gave it is gone. Errors are logged. Must not
    // be called after the component or its world is gone.
    virtual void call(ComponentRef self, const VarList& arguments) const = 0;
};

// Fields of a registered struct, in any order.
struct VarStruct {
    std::vector<std::pair<std::string, Var>> fields;

    const Var* find(std::string_view name) const;
    friend bool operator==(const VarStruct&, const VarStruct&);
};

// A value of any type that a property, parameter, or event field can have. This is what passes between C++ and Lua.
// It differs from Value, which is what passes between memory and files.
struct Var {
    using Data = std::variant<std::monostate, bool, std::int64_t, double, std::string, Vec2, Rect, Color, ObjectRef,
                              ComponentRef, AssetPointer, VarList, VarStruct, std::shared_ptr<const Value>,
                              std::shared_ptr<Opaque>, SharedObject>;
    Data data;

    Var() = default;
    template <class T>
        requires(!std::is_same_v<std::remove_cvref_t<T>, Var> && std::is_constructible_v<Data, T &&>)
    Var(T&& value) : data(std::forward<T>(value)) {}

    bool isNull() const { return data.index() == 0; }
    template <class T>
    const T* get() const {
        return std::get_if<T>(&data);
    }
    // For error messages, such as "a number".
    std::string_view typeName() const;

    friend bool operator==(const Var&, const Var&) = default;
};

inline const Var* VarStruct::find(std::string_view name) const {
    for (const auto& [key, value] : fields) {
        if (key == name) {
            return &value;
        }
    }
    return nullptr;
}

inline bool operator==(const VarStruct& a, const VarStruct& b) {
    return a.fields == b.fields;
}

}  // namespace mutt::collie
