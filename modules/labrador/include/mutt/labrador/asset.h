#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "mutt/basenji/handle.h"
#include "mutt/collie/registry.h"
#include "mutt/collie/serialize.h"

namespace mutt::labrador {

// Bytes that an asset holds for as long as it is loaded. An asset type can have `AssetMemory memoryUse() const`.
struct AssetMemory {
    std::size_t main = 0;
    std::size_t gpu = 0;
};

// The place where one loaded asset lives. References share it.
class AssetSlot final : public collie::AssetBase {
public:
    const Id128& id() const override { return id_; }
    const std::string& path() const override { return path_; }
    // The type name from the loader, such as "Texture".
    const std::string& typeName() const { return typeName_; }
    // False if loading failed. A placeholder may still be available.
    bool isLoaded() const { return loaded_; }
    // Changes whenever references see another version. What was built from the asset is then out of date.
    std::uint32_t version() const { return version_; }

private:
    friend class AssetManager;
    friend class LoadContext;
    template <class T>
    friend class AssetRef;

    Id128 id_;
    std::string path_;
    std::string typeName_;
    bool found_ = false;  // there is a file for it, which may still be broken
    bool loaded_ = false;
    std::uint32_t version_ = 0;
    bool loading_ = false;
    std::shared_ptr<void> object_;
    std::vector<std::shared_ptr<AssetSlot>> dependencies_;
    // Other files that it was imported from.
    std::vector<std::string> sources_;
    // What it refers to without loading it. See AssetReferences.
    std::vector<collie::AssetReference> contents_;
};

// Not counted. AssetManager::get returns nullptr for it once the asset is unloaded.
template <class T>
struct AssetHandle {
    Handle<AssetSlot> slot;
    friend bool operator==(AssetHandle, AssetHandle) = default;
};

// Keeps an asset loaded for as long as the reference exists. An asset type T has:
//   static constexpr const char* assetTypeName = "Texture";
//   using Decoded = ...;   // plain data made by its loader
template <class T>
class AssetRef {
public:
    AssetRef() = default;
    explicit AssetRef(std::shared_ptr<AssetSlot> slot) : slot_(std::move(slot)) {}

    // nullptr if the reference is empty, or if the asset did not load and its type has no placeholder.
    const T* get() const { return slot_ ? static_cast<const T*>(slot_->object_.get()) : nullptr; }
    // Loaders and tools may change an asset. Everything else treats it as read-only.
    T* getMutable() const { return slot_ ? static_cast<T*>(slot_->object_.get()) : nullptr; }
    const T* operator->() const { return get(); }
    const T& operator*() const { return *get(); }
    explicit operator bool() const { return get() != nullptr; }

    const std::shared_ptr<AssetSlot>& slot() const { return slot_; }
    // 0 for an empty reference. See AssetSlot.
    std::uint32_t version() const { return slot_ ? slot_->version() : 0; }
    // Empty text for an empty reference.
    std::string path() const { return slot_ ? slot_->path() : std::string(); }

    friend bool operator==(const AssetRef&, const AssetRef&) = default;

private:
    std::shared_ptr<AssetSlot> slot_;
};

}  // namespace mutt::labrador

namespace mutt::collie {

template <class T>
struct TypeTraits<labrador::AssetRef<T>> {
    static PropertyType describe(const TypeRegistry&) { return {.kind = Kind::Asset, .assetType = T::assetTypeName}; }
    static Var toVar(const TypeRegistry&, const labrador::AssetRef<T>& value) {
        return value.slot() ? Var(AssetPointer(value.slot())) : Var();
    }
    static Result<labrador::AssetRef<T>> fromVar(const TypeRegistry&, const Var& var) {
        if (var.isNull()) {
            return labrador::AssetRef<T>();
        }
        const AssetPointer* pointer = var.get<AssetPointer>();
        auto slot = pointer ? std::dynamic_pointer_cast<labrador::AssetSlot>(*pointer) : nullptr;
        if (!slot) {
            return wrongType(std::string("an asset of type ") + T::assetTypeName, var);
        }
        if (slot->typeName() != T::assetTypeName) {
            return Error(ErrorCode::InvalidArgument, slot->path() + " is an asset of type " + slot->typeName() +
                                                         ", but the type " + T::assetTypeName + " is needed");
        }
        return labrador::AssetRef<T>(std::move(slot));
    }
};

}  // namespace mutt::collie
