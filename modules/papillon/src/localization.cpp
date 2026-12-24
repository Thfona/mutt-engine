#include "mutt/papillon/localization.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/collie/value.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/text_renderer.h"
#include "mutt/papillon/elements.h"

namespace mutt::papillon {
namespace {

constexpr const char* stringsFormat = "mutt.strings";
constexpr int stringsVersion = 1;

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

// Empty if it is not something that can stand in a text.
std::optional<std::string> toText(const collie::Var& value) {
    if (const auto* text = value.get<std::string>()) {
        return *text;
    }
    if (const auto* whole = value.get<std::int64_t>()) {
        return std::to_string(*whole);
    }
    if (const auto* number = value.get<double>()) {
        return std::format("{}", *number);
    }
    return std::nullopt;
}

Result<void> checkValues(const collie::Var& values) {
    if (values.isNull()) {
        return {};
    }
    if (const auto* list = values.get<collie::VarList>(); list && list->empty()) {
        return {};  // an empty table
    }
    const auto* fields = values.get<collie::VarStruct>();
    if (!fields) {
        return Error(ErrorCode::InvalidArgument, "the values must be a table with names, such as { count = 3 }");
    }
    for (const auto& [name, value] : fields->fields) {
        if (!toText(value)) {
            return Error(ErrorCode::InvalidArgument, std::format("the value \"{}\" must be text or a number", name));
        }
    }
    return {};
}

// "de-DE" and "de_de" are the same.
std::string normal(std::string_view language) {
    std::string result(language);
    std::ranges::transform(result, result.begin(), [](char c) {
        return c == '_' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return result;
}

std::string withoutRegion(const std::string& normalized) { return normalized.substr(0, normalized.find('-')); }

}  // namespace

// --- Files ---------------------------------------------------------------------------------------------------------

labrador::AssetMemory StringTable::memoryUse() const {
    std::size_t bytes = 0;
    for (const auto& [key, text] : strings_) {
        bytes += sizeof(key) + sizeof(text) + key.capacity() + text.capacity();
    }
    return {.main = bytes};
}

Result<StringTable::Decoded> StringTableLoader::decode(std::span<const std::byte> bytes, const collie::Value&) {
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    MUTT_TRY_ASSIGN(const collie::Object file, collie::parseFile(text, stringsFormat, stringsVersion));
    const collie::Value* strings = file.find("strings");
    if (!strings || !strings->asObject()) {
        return invalid("\"strings\" must be an object with a text for each key");
    }
    StringTable::Decoded result;
    for (const auto& [key, value] : *strings->asObject()) {
        if (!value.asString()) {
            return invalid(std::format("the text of \"{}\" is {}, not text", key, value.typeName()));
        }
        result.insert_or_assign(key, *value.asString());
    }
    return result;
}

Result<std::unique_ptr<StringTable>> StringTableLoader::finalize(StringTable::Decoded decoded, labrador::LoadContext&) {
    return std::make_unique<StringTable>(std::move(decoded));
}

const LocalizationSettings::Language* LocalizationSettings::find(std::string_view name) const {
    const auto it = std::ranges::find(languages, name, &Language::name);
    return it != languages.end() ? &*it : nullptr;
}

Result<LocalizationSettings> readLocalizationSettings(const collie::Value& section, labrador::AssetManager* assets) {
    LocalizationSettings settings;
    const collie::Object* object = section.asObject();
    if (!object) {
        return invalid("localization must be an object");
    }
    for (const auto& [name, value] : *object) {
        if (name != "default" && name != "languages") {
            MUTT_LOG_WARN("papillon", "localization has no setting called \"{}\"", name);
        }
    }
    if (const collie::Value* languages = object->find("languages")) {
        if (!languages->asObject()) {
            return invalid("localization.languages must be an object with a file for each language");
        }
        for (const auto& [name, value] : *languages->asObject()) {
            if (name.empty() || settings.find(name)) {
                return invalid(std::format("localization.languages contains an empty or repeated name: \"{}\"", name));
            }
            auto reference = collie::readAssetReference(value);
            if (!reference) {
                return std::move(reference).error().withContext("localization.languages." + name);
            }
            settings.languages.push_back(
                {name, assets ? assets->load<StringTable>(*reference, "the project settings") : labrador::AssetRef<StringTable>()});
        }
    }
    const collie::Value* chosen = object->find("default");
    if (chosen && !chosen->asString()) {
        return invalid("localization.default must be the name of a language");
    }
    settings.defaultLanguage = chosen                       ? *chosen->asString()
                               : settings.languages.empty() ? std::string()
                                                            : settings.languages.front().name;
    if (!settings.defaultLanguage.empty() && !settings.find(settings.defaultLanguage)) {
        return invalid(std::format("localization.default is \"{}\", which is not one of the languages",
                                   settings.defaultLanguage));
    }
    return settings;
}

std::string chooseLanguage(const LocalizationSettings& settings, const std::vector<std::string>& preferred) {
    for (const std::string& language : preferred) {
        const std::string wanted = normal(language);
        for (const auto& candidate : settings.languages) {
            if (normal(candidate.name) == wanted) {
                return candidate.name;
            }
        }
        // Another region is better than another language. One without a region comes first.
        const LocalizationSettings::Language* similar = nullptr;
        for (const auto& candidate : settings.languages) {
            const std::string name = normal(candidate.name);
            if (withoutRegion(name) == withoutRegion(wanted) && (!similar || name == withoutRegion(name))) {
                similar = &candidate;
            }
        }
        if (similar) {
            return similar->name;
        }
    }
    return settings.defaultLanguage;
}

// --- Service -------------------------------------------------------------------------------------------------------

TextService::TextService(corgi::World& world, LocalizationSettings settings, const std::vector<std::string>& preferred)
    : world_(world), settings_(std::move(settings)), language_(chooseLanguage(settings_, preferred)) {
    update();
}

void TextService::update() {
    std::vector<std::uint32_t> versions;
    for (const auto& language : settings_.languages) {
        versions.push_back(language.table.slot() ? language.table.slot()->version() : 0);
    }
    if (versions != versions_) {
        versions_ = std::move(versions);
        reported_.clear();
        ++revision_;
    }
}

Result<std::string> TextService::get(const std::string& key, const collie::Var& values) {
    MUTT_TRY(checkValues(values));
    const auto look = [&](const std::string& name) -> const std::string* {
        const auto* language = settings_.find(name);
        const StringTable* table = language ? language->table.get() : nullptr;
        return table ? table->find(key) : nullptr;
    };
    // Each problem is reported once.
    const auto report = [&](const std::string& what, const std::string& message) {
        if (reported_.emplace(language_, what).second) {
            MUTT_LOG_WARN("papillon", "{}", message);
        }
    };
    const std::string* pattern = look(language_);
    if (!pattern) {
        const std::string* other = look(settings_.defaultLanguage);
        report(key, settings_.languages.empty()
                        ? std::format("there is no text for \"{}\", because the project has no languages", key)
                        : std::format("the language \"{}\" has no text for \"{}\"", language_, key));
        pattern = other ? other : &key;
    }

    const auto* fields = values.get<collie::VarStruct>();
    std::string result;
    std::string_view rest = *pattern;
    while (true) {
        const auto open = rest.find('{');
        result += rest.substr(0, open);
        if (open == std::string_view::npos) {
            return result;
        }
        rest.remove_prefix(open);
        if (rest.starts_with("{{")) {
            result += '{';
            rest.remove_prefix(2);
            continue;
        }
        const auto close = rest.find('}');
        if (close == std::string_view::npos) {
            result += rest;
            return result;
        }
        const std::string_view name = rest.substr(1, close - 1);
        const collie::Var* value = fields ? fields->find(name) : nullptr;
        if (value) {
            result += *toText(*value);
        } else {
            report(key + "/" + std::string(name),
                   std::format("the text \"{}\" needs a value for \"{}\"", key, name));
            result += rest.substr(0, close + 1);
        }
        rest.remove_prefix(close + 1);
    }
}

Result<void> TextService::setLanguage(const std::string& name) {
    if (!settings_.find(name)) {
        return Error(ErrorCode::NotFound, std::format("the project has no language called \"{}\"", name));
    }
    if (name != language_) {
        language_ = name;
        ++revision_;
        world_.events().emit(LanguageChanged{name});
    }
    return {};
}

std::vector<std::string> TextService::languages() const {
    std::vector<std::string> names;
    for (const auto& language : settings_.languages) {
        names.push_back(language.name);
    }
    return names;
}

// --- Component -----------------------------------------------------------------------------------------------------

void LocalizedText::setKey(std::string key) {
    if (key != key_) {
        key_ = std::move(key);
        shown_ = 0;
    }
}

Result<void> LocalizedText::setValues(collie::Var values) {
    MUTT_TRY(checkValues(values));
    if (!(values == values_)) {
        values_ = std::move(values);
        shown_ = 0;
    }
    return {};
}

void LocalizedText::update(TextService& text) {
    if (shown_ == text.revision() || key_.empty()) {
        return;
    }
    shown_ = text.revision();
    auto content = text.get(key_, values_);
    if (!content) {
        return;  // the values were checked
    }
    auto* element = gameObject().getComponent<UIText>();
    auto* renderer = gameObject().getComponent<dalmatian::TextRenderer>();
    if (!element && !renderer) {
        MUTT_LOG_WARN("papillon", "the LocalizedText of \"{}\" does nothing, because there is no UIText or TextRenderer",
                      gameObject().name());
        return;
    }
    if (auto* field = gameObject().getComponent<UITextField>()) {
        // Its text belongs to the player.
        field->setPlaceholder(*content);
    } else if (element) {
        element->setText(*content);
    }
    if (renderer) {
        renderer->setText(*std::move(content));
    }
}

}  // namespace mutt::papillon
