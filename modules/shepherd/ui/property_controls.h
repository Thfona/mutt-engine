#pragma once

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/shepherd/inspection.h"
#include "session.h"

namespace mutt::shepherd::ui {

// One control for each type of property, for the Inspector and every window with settings.
// See docs/specs/shepherd.md §4.4.
class PropertyControls {
public:
    static constexpr const char* mixedText = "mixed";
    using Values = std::vector<collie::Var>;
    using Edit = std::optional<Change>;

    // For previews. Must outlive the next controls.
    void setTextures(const TextureLookup* textures) { textures_ = textures; }

    // Shows a value, which can differ between several objects, and returns how to change it on each of them.
    Edit control(Session& session, const collie::Property& property, const collie::PropertyType& type,
                 const Values& values);
    // A table with the properties of a struct that is stored as data, such as import settings. Values that are the
    // default are left out of the data. Returns whether something changed.
    bool drawData(Session& session, const collie::TypeInfo& type, collie::Object& data,
                  std::span<const std::string_view> hidden = {});

private:
    // Keeps what it has loaded, so that a missing file is reported once and not in every frame.
    class References final : public collie::ReferenceReader {
    public:
        void begin(labrador::AssetManager& assets);
        Result<collie::Var> object(const collie::FileReference& reference) override;
        Result<collie::Var> component(const collie::FileReference& reference) override;
        Result<collie::Var> asset(const collie::AssetReference& reference, const std::string& assetType) override;

    private:
        struct Known {
            collie::AssetPointer asset;
            int frame = 0;  // that it was last used in
        };
        labrador::AssetManager* assets_ = nullptr;
        std::map<std::string, Known> known_;
        int frame_ = 0;
    };

    Edit numberControl(const char* id, const collie::Property& property, bool whole, const Values& values);
    Edit partsControl(const collie::Property& property, const Values& values);
    Edit structControl(Session& session, const collie::PropertyType& type, const Values& values);
    Edit arrayControl(Session& session, const collie::Property& property, const collie::PropertyType& type,
                      const Values& values);
    Edit assetControl(Session& session, const collie::PropertyType& type, const Values& values);
    Edit referenceControl(Session& session, const collie::PropertyType& type, const Values& values);

    const TextureLookup* textures_ = nullptr;
    ImGuiID listId_ = 0;  // the list that is being shown
    std::string search_;
    References references_;
};

}  // namespace mutt::shepherd::ui
