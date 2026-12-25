#include "mutt/collie/registry.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

#include "mutt/beagle/log.h"

namespace mutt::collie {

std::string_view Var::typeName() const {
    switch (data.index()) {
        case 0: return "nothing";
        case 1: return "true or false";
        case 2:
        case 3: return "a number";
        case 4: return "text";
        case 5: return "a Vec2";
        case 6: return "a Rect";
        case 7: return "a Color";
        case 8: return "a GameObject";
        case 9: return "a component";
        case 10: return "an asset";
        case 11: return "a list";
        case 12: return "a table with named fields";
        case 13: return "plain data";
        case 15: return "an engine object";
        default: return "a script value";
    }
}

std::string PropertyType::name() const {
    switch (kind) {
        case Kind::None: return "nothing";
        case Kind::Bool: return "boolean";
        case Kind::Int32:
        case Kind::Int64: return "integer";
        case Kind::Float:
        case Kind::Double: return "number";
        case Kind::String: return "string";
        case Kind::Vec2: return "Vec2";
        case Kind::Rect: return "Rect";
        case Kind::Color: return "Color";
        case Kind::Enum:
        case Kind::Shared:
        case Kind::Struct: return type ? type->name : "unregistered type";
        case Kind::Object: return "GameObject";
        case Kind::Component: return type ? type->name : "Component";
        case Kind::Asset: return assetType;
        case Kind::Array: return "list of " + element->name();
        case Kind::Callback: return "function";
        case Kind::Raw: return "data";
        case Kind::Any:
        case Kind::Plain: return "any";
        case Kind::Data: return "table";
    }
    return "unknown";
}

std::string labelFor(std::string_view name) {
    std::string label;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const auto isUpper = [&](std::size_t at) { return at < name.size() && name[at] >= 'A' && name[at] <= 'Z'; };
        // Abbreviations stay together: "baseURLPath" becomes "Base URL Path".
        if (i > 0 && isUpper(i) && (!isUpper(i - 1) || (i + 1 < name.size() && !isUpper(i + 1)))) {
            label += ' ';
        }
        label += i == 0 && name[i] >= 'a' && name[i] <= 'z' ? static_cast<char>(name[i] - 'a' + 'A') : name[i];
    }
    return label;
}

Error wrongType(std::string_view expected, const Var& actual) {
    return Error(ErrorCode::InvalidArgument, std::format("expected {}, but got {}", expected, actual.typeName()));
}

Result<double> TypeTraits<double>::fromVar(const TypeRegistry&, const Var& var) {
    if (const double* value = var.get<double>()) {
        return *value;
    }
    if (const std::int64_t* value = var.get<std::int64_t>()) {
        return static_cast<double>(*value);
    }
    return wrongType("a number", var);
}

Result<std::int64_t> TypeTraits<std::int64_t>::fromVar(const TypeRegistry&, const Var& var) {
    if (const std::int64_t* value = var.get<std::int64_t>()) {
        return *value;
    }
    if (const double* value = var.get<double>()) {
        // 2^63 is exact as a double, unlike the largest 64-bit integer.
        if (std::trunc(*value) == *value && *value >= -0x1p63 && *value < 0x1p63) {
            return static_cast<std::int64_t>(*value);
        }
        return Error(ErrorCode::InvalidArgument, std::format("expected a whole number, but got {}", *value));
    }
    return wrongType("a whole number", var);
}

Result<std::int32_t> TypeTraits<std::int32_t>::fromVar(const TypeRegistry& registry, const Var& var) {
    MUTT_TRY_ASSIGN(const std::int64_t value, TypeTraits<std::int64_t>::fromVar(registry, var));
    if (value < std::numeric_limits<std::int32_t>::min() || value > std::numeric_limits<std::int32_t>::max()) {
        return Error(ErrorCode::InvalidArgument, std::format("{} is too large", value));
    }
    return static_cast<std::int32_t>(value);
}

namespace {

// Returns whether anything changed.
template <class T>
bool clampNumber(T& value, const std::optional<double>& min, const std::optional<double>& max) {
    const T before = value;
    if (min && static_cast<double>(value) < *min) {
        value = static_cast<T>(*min);
    }
    if (max && static_cast<double>(value) > *max) {
        value = static_cast<T>(*max);
    }
    return value != before;
}

template <class... T>
bool allFinite(T... numbers) {
    return (std::isfinite(numbers) && ...);
}

// With isFloat, the number becomes a float later, which holds less.
bool isFinite(const Var& value, bool isFloat) {
    if (const auto* number = value.get<double>()) {
        return isFloat ? allFinite(static_cast<float>(*number)) : allFinite(*number);
    }
    if (const auto* vector = value.get<Vec2>()) {
        return allFinite(vector->x, vector->y);
    }
    if (const auto* rect = value.get<Rect>()) {
        return allFinite(rect->x, rect->y, rect->width, rect->height);
    }
    if (const auto* color = value.get<Color>()) {
        return allFinite(color->r, color->g, color->b, color->a);
    }
    if (const auto* list = value.get<VarList>()) {
        return std::ranges::all_of(*list, [&](const Var& item) { return isFinite(item, isFloat); });
    }
    if (const auto* fields = value.get<VarStruct>()) {
        return std::ranges::all_of(fields->fields, [&](const auto& field) { return isFinite(field.second, isFloat); });
    }
    return true;
}

// No comparison with such a number is true, so a range does not stop it.
bool isUndefined(const Var& value) {
    const auto* number = value.get<double>();
    const auto* vector = value.get<Vec2>();
    return (number && std::isnan(*number)) || (vector && (std::isnan(vector->x) || std::isnan(vector->y)));
}

bool isMissing(const PropertyType& type) {
    if (type.kind == Kind::Array) {
        return type.element && isMissing(*type.element);
    }
    return (type.kind == Kind::Enum || type.kind == Kind::Struct || type.kind == Kind::Shared) && !type.type;
}

}  // namespace

Result<void> Property::set(void* object, Var value) const {
    const auto notFinite = [] {
        return Error(ErrorCode::InvalidArgument,
                     "the number is infinite or undefined, for example because something was divided by zero");
    };
    if (min || max) {
        if (isUndefined(value)) {
            return notFinite();
        }
        bool clamped = false;
        if (auto* integer = std::get_if<std::int64_t>(&value.data)) {
            clamped = clampNumber(*integer, min, max);
        } else if (auto* real = std::get_if<double>(&value.data)) {
            clamped = clampNumber(*real, min, max);
        } else if (auto* vector = std::get_if<Vec2>(&value.data)) {
            clamped = clampNumber(vector->x, min, max);
            clamped = clampNumber(vector->y, min, max) || clamped;
        }
        if (clamped) {
            MUTT_LOG_WARN("collie", "{} is outside its allowed range{}{}, and was changed to fit", name,
                          min ? std::format(", from {}", *min) : "", max ? std::format(", up to {}", *max) : "");
        }
    }
    const Kind kind = type.kind == Kind::Array && type.element ? type.element->kind : type.kind;
    if (!anyNumber && !isFinite(value, kind == Kind::Float)) {
        return notFinite();
    }
    return rawSet(object, value);
}

Result<Var> Method::call(void* object, std::vector<Var> arguments) const { return callWith(object, arguments); }

Result<Var> Method::callWith(void* object, std::vector<Var>& arguments) const {
    if (arguments.size() > parameters.size()) {
        return Error(ErrorCode::InvalidArgument, std::format("{} takes at most {} argument(s), but got {}", name,
                                                             parameters.size(), arguments.size()));
    }
    for (std::size_t i = arguments.size(); i < parameters.size(); ++i) {
        if (!parameters[i].type.optional) {
            return Error(ErrorCode::InvalidArgument,
                         std::format("{} is missing the argument \"{}\"", name, parameters[i].name));
        }
    }
    arguments.resize(parameters.size());
    return invoke(object, arguments);
}

bool TypeInfo::isA(const TypeInfo& other) const {
    for (const TypeInfo* type = this; type; type = type->base) {
        if (type == &other) {
            return true;
        }
    }
    return false;
}

const Property* TypeInfo::findProperty(std::string_view propertyName) const {
    const auto it = std::ranges::find(properties, propertyName, &Property::name);
    return it != properties.end() ? &*it : nullptr;
}

const Method* TypeInfo::findMethod(std::string_view methodName) const {
    const auto it = std::ranges::find(methods, methodName, &Method::name);
    return it != methods.end() ? &*it : nullptr;
}

TypeInfo& TypeRegistry::add(std::string name, TypeKind kind, std::type_index type) {
    MUTT_ASSERT_MSG(!finished_, "types can only be registered at startup");
    auto info = std::make_unique<TypeInfo>();
    info->name = name;
    info->kind = kind;
    info->cppType = type;
    auto& names = kind == TypeKind::Event ? events_ : byName_;
    if (!names.emplace(name, info.get()).second) {
        addProblem("the name " + name + " is registered twice");
    }
    if (!byType_.emplace(type, info.get()).second) {
        addProblem("the type of " + name + " is already registered under another name");
    }
    types_.push_back(std::move(info));
    return *types_.back();
}

void TypeRegistry::checkRequirements() {
    for (const auto& type : types_) {
        for (Requirement& requirement : type->requirements) {
            requirement.describe(requirement, *this);
            if (!requirement.type || !requirement.add || requirement.type->kind != TypeKind::Component) {
                addProblem(type->name + " requires a component that is not registered");
            } else if (!requirement.add->create) {
                addProblem(type->name + " requires " + requirement.type->name + ", but does not say which kind to add");
            }
        }
    }
    if (!problems_.empty()) {
        return;
    }
    // Adding a component adds its requirements first, which would never end if they led back to it.
    std::unordered_map<const TypeInfo*, bool> done;
    const std::function<bool(const TypeInfo&)> isEndless = [&](const TypeInfo& type) {
        const auto [it, isNew] = done.emplace(&type, false);
        if (!isNew) {
            return !it->second;
        }
        const bool endless = std::ranges::any_of(
            type.requirements, [&](const Requirement& requirement) { return isEndless(*requirement.add); });
        done[&type] = !endless;
        return endless;
    };
    for (const auto& type : types_) {
        if (!done.contains(type.get()) && isEndless(*type)) {
            addProblem("the requirements of " + type->name + " lead back to itself");
        }
    }
}

Result<void> TypeRegistry::finish() {
    for (const auto& type : types_) {
        for (Property& property : type->properties) {
            property.type = property.describe(*this);
            if (isMissing(property.type)) {
                addProblem(type->name + "." + property.name + " has a type that is not registered");
            }
        }
        for (Method& method : type->methods) {
            method.describe(method, *this);
            bool missing = std::ranges::any_of(method.results, isMissing);
            bool optional = false;
            for (const Parameter& parameter : method.parameters) {
                missing = missing || isMissing(parameter.type);
                // The engine fills in the last one of a method that waits.
                const bool isFilled = method.waits && &parameter == &method.parameters.back();
                if (optional && !parameter.type.optional && !isFilled) {
                    addProblem(type->name + "." + method.name + " has a required parameter after an optional one");
                }
                optional = parameter.type.optional;
            }
            if (method.waits && (method.parameters.empty() || method.parameters.back().type.kind != Kind::Callback)) {
                addProblem(type->name + "." + method.name + " waits, but its last parameter is not a function");
            }
            if (missing) {
                addProblem(type->name + "." + method.name + " uses a type that is not registered");
            }
        }
    }
    checkRequirements();
    if (problems_.empty()) {
        for (const auto& type : types_) {
            std::unique_ptr<Reflected> component = type->create ? type->create() : nullptr;
            const std::shared_ptr<void> object = type->construct ? type->construct() : nullptr;
            const void* pointer = component ? TypeInfo::pointer(*component) : object.get();
            if (pointer) {
                for (Property& property : type->properties) {
                    // Read-only values are often calculated from the object that owns the component, and never saved.
                    if (!property.readOnly) {
                        property.defaultValue = property.get(pointer);
                    }
                }
            }
        }
    }
    finished_ = true;
    if (problems_.empty()) {
        return {};
    }
    std::string text = "type registration failed";
    for (const std::string& problem : problems_) {
        text += "\n  " + problem;
    }
    return Error(ErrorCode::InvalidArgument, text);
}

const TypeInfo* TypeRegistry::findByName(std::string_view name) const {
    const auto it = byName_.find(std::string(name));
    return it != byName_.end() ? it->second : nullptr;
}

const TypeInfo* TypeRegistry::findEvent(std::string_view name) const {
    const auto it = events_.find(std::string(name));
    return it != events_.end() ? it->second : nullptr;
}

const TypeInfo* TypeRegistry::find(std::type_index type) const {
    const auto it = byType_.find(type);
    return it != byType_.end() ? it->second : nullptr;
}

VarStruct structToVar(const TypeInfo& type, const void* object) {
    VarStruct result;
    result.fields.reserve(type.properties.size());
    for (const Property& property : type.properties) {
        result.fields.emplace_back(property.name, property.get(object));
    }
    return result;
}

Result<void> structFromVar(const TypeInfo& type, void* object, const Var& var) {
    // An empty Lua table has no way to say whether it is a list or a struct.
    if (const auto* list = var.get<VarList>(); list && list->empty()) {
        return {};
    }
    const auto* fields = var.get<VarStruct>();
    if (!fields) {
        return wrongType("a table with named fields", var);
    }
    for (const auto& [name, value] : fields->fields) {
        const Property* property = type.findProperty(name);
        if (!property) {
            return Error(ErrorCode::InvalidArgument, std::format("{} has no field \"{}\"", type.name, name));
        }
        if (auto result = property->set(object, value); !result) {
            return std::move(result).error().withContext(name);
        }
    }
    return {};
}

}  // namespace mutt::collie
