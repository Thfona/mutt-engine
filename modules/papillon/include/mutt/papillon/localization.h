#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mutt/collie/registry.h"
#include "mutt/corgi/component.h"
#include "mutt/corgi/world.h"
#include "mutt/labrador/asset_manager.h"

// Text in the language of the player. See docs/specs/papillon.md §7.1.

namespace mutt::papillon {

// The texts of one language, by their keys.
class StringTable {
public:
    static constexpr const char* assetTypeName = "StringTable";
    using Decoded = std::map<std::string, std::string, std::less<>>;

    explicit StringTable(Decoded strings) : strings_(std::move(strings)) {}
    // nullptr if it is missing.
    const std::string* find(std::string_view key) const {
        const auto it = strings_.find(key);
        return it != strings_.end() ? &it->second : nullptr;
    }
    const Decoded& strings() const { return strings_; }
    labrador::AssetMemory memoryUse() const;

private:
    Decoded strings_;
};

// Reads .strings files.
class StringTableLoader final : public labrador::AssetLoader<StringTable> {
public:
    Result<StringTable::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    Result<std::unique_ptr<StringTable>> finalize(StringTable::Decoded decoded, labrador::LoadContext& context) override;
};

// The languages of a game, from its project file.
struct LocalizationSettings {
    struct Language {
        std::string name;  // such as "en" or "pt-BR"
        labrador::AssetRef<StringTable> table;
    };
    std::vector<Language> languages;
    // Empty only if there are no languages.
    std::string defaultLanguage;

    const Language* find(std::string_view name) const;
};
// Without assets, the tables stay empty.
Result<LocalizationSettings> readLocalizationSettings(const collie::Value& section, labrador::AssetManager* assets);

// The language of the game that suits a player best. Their languages are in the order in which they prefer them.
std::string chooseLanguage(const LocalizationSettings& settings, const std::vector<std::string>& preferred);

// Sent on the world channel.
struct LanguageChanged {
    std::string language;
};

// What scripts know as Text.
class TextService final : public collie::Reflected {
public:
    TextService(corgi::World& world, LocalizationSettings settings, const std::vector<std::string>& preferred);

    // The text for a key. {name} is replaced by the value of that name, and {{ stands for a bracket. The values are a
    // VarStruct, or nothing.
    Result<std::string> get(const std::string& key, const collie::Var& values = {});
    const std::string& language() const { return language_; }
    // Sends LanguageChanged if it is another one.
    Result<void> setLanguage(const std::string& name);
    std::vector<std::string> languages() const;

    // Changes whenever a key can have another text.
    std::uint64_t revision() const { return revision_; }
    // Notices tables that were loaded again.
    void update();

private:
    corgi::World& world_;
    LocalizationSettings settings_;
    std::string language_;
    std::uint64_t revision_ = 1;
    std::vector<std::uint32_t> versions_;
    std::set<std::pair<std::string, std::string>> reported_;  // languages and keys
};

// Keeps the text of the UIText or TextRenderer on its object up to date, or the placeholder of a UITextField.
class LocalizedText final : public corgi::Component {
public:
    const std::string& key() const { return key_; }
    void setKey(std::string key);
    const collie::Var& values() const { return values_; }
    // The values to insert, as a VarStruct.
    Result<void> setValues(collie::Var values);

    // Once per frame, before anything is drawn.
    void update(TextService& text);

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    std::string key_;
    collie::Var values_;
    std::uint64_t shown_ = 0;  // the revision of the texts. 0 if it is out of date
};

}  // namespace mutt::papillon
