#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/collie/registry.h"
#include "mutt/collie/value.h"

// Moves properties between objects and Value trees. See docs/specs/collie.md §2 and §3.

namespace mutt::collie {

// An object or component as it is written in a file. The path has one ID in M0. Longer paths reach into prefabs.
struct FileReference {
    std::vector<Id64> path;
    std::optional<Id64> component;
};

// The ID is authoritative if it is set, and the path is a readable hint. Hand-written files may give only the path.
struct AssetReference {
    Id128 id;
    std::string path;
};

// Turns references in a file into live ones. An error leaves the reference empty and is logged.
class ReferenceReader {
public:
    virtual ~ReferenceReader() = default;
    virtual Result<Var> object(const FileReference& reference) = 0;
    virtual Result<Var> component(const FileReference& reference) = 0;
    virtual Result<Var> asset(const AssetReference& reference, const std::string& assetType) = 0;
};

// Finds the file reference of a live object. An empty result is written as null.
class ReferenceWriter {
public:
    virtual ~ReferenceWriter() = default;
    virtual std::optional<FileReference> object(ObjectRef reference) const = 0;
    virtual std::optional<FileReference> component(ComponentRef reference) const = 0;
};

Value writeReference(const FileReference& reference);
Result<FileReference> readReference(const Value& value);
Result<AssetReference> readAssetReference(const Value& value);
// Every asset reference in a value, in the order of the file and without repetitions.
std::vector<AssetReference> findAssetReferences(const Object& value);

Result<Value> toValue(const PropertyType& type, const Var& var, const ReferenceWriter* references);
// References may be null for data that cannot contain any.
Result<Var> fromValue(const PropertyType& type, const Value& value, ReferenceReader* references);

// Writes every saved property that differs from its default, in registration order.
Result<Object> writeProperties(const TypeInfo& type, const void* object, const ReferenceWriter* references);

// Sets the listed properties through their setters. A value of the wrong type is an error. Unknown properties are
// moved to unknown if it is given, and reported with a warning. where describes the object in messages.
Result<void> readProperties(const TypeInfo& type, void* object, const Object& values, ReferenceReader* references,
                            std::string_view where, Object* unknown = nullptr);

// Reads a registered struct, such as a project section. A null value gives the defaults. References may be null for data
// that cannot contain any.
template <class T>
Result<T> readStruct(const TypeRegistry& registry, const Value& value, std::string_view where,
                     ReferenceReader* references = nullptr) {
    const TypeInfo* type = registry.find<T>();
    MUTT_ASSERT_MSG(type, "the struct is not registered");
    T result;
    if (value.isNull()) {
        return result;
    }
    const Object* object = value.asObject();
    if (!object) {
        return Error(ErrorCode::InvalidData,
                     std::string(where) + " must be an object, not " + std::string(value.typeName()));
    }
    MUTT_TRY(readProperties(*type, &result, *object, references, where));
    return result;
}

}  // namespace mutt::collie
