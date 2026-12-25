#include "mutt/terrier/lua_reference.h"

#include <algorithm>
#include <format>

#include "mutt/husky/reference.h"

namespace mutt::terrier {
namespace {

using collie::Kind;
using collie::Method;
using collie::Property;
using collie::PropertyType;
using collie::TypeInfo;
using collie::TypeKind;

// How a type is called in Lua.
std::string nameOf(const PropertyType& type) {
    std::string name;
    switch (type.kind) {
        case Kind::Asset: name = type.assetType + " path"; break;
        case Kind::Array: name = "list of " + nameOf(*type.element); break;
        default: name = type.name(); break;
    }
    return type.optional ? name + " or nil" : name;
}

// Keeps a table row in one piece.
std::string cell(std::string text) {
    for (std::size_t i = text.find('|'); i != std::string::npos; i = text.find('|', i + 2)) {
        text.insert(i, 1, '\\');
    }
    return text;
}

class Writer {
public:
    explicit Writer(const collie::TypeRegistry& registry) : registry_(registry) {}

    std::string write() {
        text_ =
            "# Lua reference\n\n"
            "Everything that scripts can use in this version of the engine. [The Lua "
            "API](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/lua-api.md) explains "
            "how it fits together.\n\n"
            "This file is generated. To update it, build the target `mutt_update_reference`.\n";
        heading("Global functions");
        builtIns("");
        heading("Values");
        for (const char* name : {"Vec2", "Rect", "Color"}) {
            line("\n### " + std::string(name) + "\n");
            builtIns(name);
        }
        heading("Scripts");
        line("Every script instance has these.\n");
        builtIns("Script");
        line("\n### Subscription\n");
        line("Returned by every `subscribe`.\n");
        builtIns("Subscription");
        line("\n### Task\n");
        line("Returned by `start`, `after`, and `every`.\n");
        builtIns("Task");
        line("\n### Wait\n");
        line("These only work in a task. They stop it, and the game goes on.\n");
        builtIns("Wait");
        line("\n### Properties\n");
        line("A script lists its properties in the table that it returns. The editor shows them, and scenes save them. They "
             "are fields of `self`, which have their values before `OnCreate`.\n");
        line("```lua\nPlayer.properties = {\n    { \"speed\", 6, min = 0, tooltip = \"Units per second\" },\n"
             "    { \"lives\", 3, integer = true },\n    { \"mode\", \"walk\", choices = { \"walk\", \"fly\" } },\n"
             "    { \"target\", Property.object() },\n}\n```\n");
        line("The default sets the type. `Property` declares types without an obvious default. The options are `min`, "
             "`max`, `step`, `tooltip`, `label`, `integer` for numbers, and `choices` for text.\n");
        builtIns("Property");

        heading("Objects");
        for (const TypeInfo* type : sorted(TypeKind::Object)) {
            describe(*type, type->name, "object");
        }
        heading("Components");
        line("### Every component\n");
        builtIns("Component");
        for (const TypeInfo* type : sorted(TypeKind::Component)) {
            if (type->name != "Script") {
                describe(*type, type->name, "component");
            }
        }
        heading("Services");
        for (const char* name : {"World", "Log"}) {
            line("\n### " + std::string(name) + "\n");
            builtIns(name);
        }
        for (const TypeInfo* type : sorted(TypeKind::Service)) {
            describe(*type, type->name, "");
        }
        heading("Events");
        for (const TypeInfo* type : sorted(TypeKind::Event)) {
            describe(*type, type->name, "event");
        }
        // Only those that something above mentions. Others are sections of the project file.
        heading("Tables");
        for (std::size_t i = 0; i < used_.size(); ++i) {
            if (used_[i]->kind == TypeKind::Struct) {
                describe(*used_[i], used_[i]->name, "table");
            }
        }
        heading("Names");
        line("Text with one of these values.\n");
        line("| Type | Values |\n|---|---|");
        for (const TypeInfo* type : used_) {
            if (type->kind == TypeKind::Enum) {
                std::string values;
                for (const auto& [name, value] : type->enumerators) {
                    values += (values.empty() ? "`\"" : ", `\"") + name + "\"`";
                }
                line(std::format("| {} | {} |", type->name, values));
            }
        }
        // Headings right after each other leave two empty lines.
        for (std::size_t i = text_.find("\n\n\n"); i != std::string::npos; i = text_.find("\n\n\n", i)) {
            text_.erase(i, 1);
        }
        return std::move(text_);
    }

private:
    void line(const std::string& text) { text_ += text + "\n"; }
    void heading(const std::string& text) { line("\n## " + text + "\n"); }

    std::vector<const TypeInfo*> sorted(TypeKind kind) const {
        std::vector<const TypeInfo*> types;
        for (const auto& type : registry_.types()) {
            if (type->kind == kind) {
                types.push_back(type.get());
            }
        }
        std::ranges::sort(types, {}, &TypeInfo::name);
        return types;
    }

    // Structs and enums are described if something uses them.
    std::string use(const PropertyType& type) {
        const PropertyType& inner = type.kind == Kind::Array ? *type.element : type;
        if (inner.type && (inner.kind == Kind::Struct || inner.kind == Kind::Enum) &&
            std::ranges::find(used_, inner.type) == used_.end()) {
            used_.push_back(inner.type);
        }
        return nameOf(type);
    }

    void builtIns(std::string_view owner) {
        line("| Member | Meaning |\n|---|---|");
        for (const husky::BuiltInMember& member : husky::builtInMembers()) {
            if (member.owner == owner) {
                line(std::format("| `{}` | {} |", cell(member.signature), cell(member.description)));
            }
        }
    }

    void describe(const TypeInfo& type, const std::string& title, std::string_view variable) {
        line("\n### " + title + "\n");
        line(type.description);
        if (type.base) {
            line(std::format("\nIt is also a {}, and has everything listed there.", type.base->name));
        }
        std::string properties;
        for (const Property& property : type.properties) {
            // Data without a Lua form, such as the cells of a tilemap.
            if (property.type.kind == Kind::Raw || (type.base && type.base->findProperty(property.name))) {
                continue;
            }
            std::string meaning = property.tooltip;
            const auto add = [&](const std::string& note) { meaning += (meaning.empty() ? "" : ". ") + note; };
            if (property.min && property.max) {
                add(std::format("From {} to {}", *property.min, *property.max));
            } else if (property.min) {
                add(std::format("At least {}", *property.min));
            }
            if (property.readOnly && type.kind != TypeKind::Event && type.kind != TypeKind::Struct) {
                add("Read-only");
            }
            properties += std::format("| `{}` | {} | {} |\n", property.name, use(property.type), cell(meaning));
        }
        if (!properties.empty()) {
            line("\n| Field | Type | Meaning |\n|---|---|---|");
            text_ += properties;
        }
        std::string methods;
        for (const Method& method : type.methods) {
            if (type.base && type.base->findMethod(method.name)) {
                continue;
            }
            std::string parameters;
            // The engine fills in the last one of a method that waits.
            for (const collie::Parameter& parameter :
                 std::span(method.parameters).first(method.parameters.size() - (method.waits ? 1 : 0))) {
                parameters += (parameters.empty() ? "" : ", ") + parameter.name + ": " + use(parameter.type);
            }
            std::string results;
            for (const PropertyType& result : method.results) {
                results += (results.empty() ? "" : ", ") + use(result);
            }
            const std::string prefix = variable.empty() ? type.name + "." : std::string(variable) + ":";
            methods += std::format("| `{}{}({})` | {} | {} |\n", prefix, method.name, parameters,
                                   results.empty() ? "nothing" : results, cell(method.description));
        }
        if (type.kind == TypeKind::Object) {
            for (const husky::BuiltInMember& member : husky::builtInMembers()) {
                if (member.owner == type.name) {
                    methods += std::format("| `{}` | | {} |\n", cell(member.signature), cell(member.description));
                }
            }
        }
        if (!methods.empty()) {
            line("\n| Function | Returns | Meaning |\n|---|---|---|");
            text_ += methods;
        }
    }

    const collie::TypeRegistry& registry_;
    std::vector<const TypeInfo*> used_;
    std::string text_;
};

}  // namespace

std::string writeLuaReference(const collie::TypeRegistry& registry) { return Writer(registry).write(); }

}  // namespace mutt::terrier
