#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/collie/serialize.h"
#include "mutt/collie/value.h"
#include "mutt/newfoundland/platform.h"
#include "mutt/shepherd/document.h"
#include "mutt/vizsla/actions.h"

// Commands of the project settings, which change project.mutt. See docs/specs/shepherd.md §2.2.

namespace mutt::shepherd {

// Changes the content of the project file as one undo step. Settings that a module refuses are an error, and nothing
// changes.
Result<void> changeProject(Document& document, std::string name, const std::function<void(collie::Object& file)>& make);
// Replaces one section, such as "physics".
Result<void> changeSection(Document& document, std::string name, std::string_view section, collie::Object data);

// --- Layers, in the data of the "rendering" or "physics" section ---

// The old name becomes an alias, so that scenes and scripts can go on using it.
Result<void> renameLayer(collie::Object& section, const std::string& from, const std::string& to);
std::vector<std::string> layerNames(const collie::Object& section);
// Whether a layer of the rendering section is sorted by height.
bool isVerticalLayer(const collie::Object& rendering, std::string_view name);
void setVerticalLayer(collie::Object& rendering, std::string_view name, bool vertical);
// Whether lights change what is on a layer of the rendering section.
bool isLitLayer(const collie::Object& rendering, std::string_view name);
void setLitLayer(collie::Object& rendering, std::string_view name, bool lit);
// Moves a layer to another place in the list.
void moveLayer(collie::Object& section, std::size_t from, std::size_t to);
// Together with what refers to it. The last layer has to stay.
Result<void> removeLayer(collie::Object& section, const std::string& name);
// Whether two layers of the physics section interact.
bool layersInteract(const collie::Object& physics, std::string_view a, std::string_view b);
void setLayersInteract(collie::Object& physics, const std::string& a, const std::string& b, bool interact);

// --- Audio groups, in the data of the "audio" section ---

// The groups of the project and those that always exist, which are music, effects, and ui.
bool isBuiltInGroup(std::string_view name);
// A built-in group keeps its name.
Result<void> renameGroup(collie::Object& audio, const std::string& from, const std::string& to);

// --- Languages, in the data of the "localization" section ---

struct Language {
    std::string name;  // such as "en" or "pt-BR"
    collie::AssetReference file{};
};
std::vector<Language> languagesOf(const collie::Object& localization);
// The first language if none was chosen, and empty without languages.
std::string defaultLanguage(const collie::Object& localization);
// The first one becomes the default.
Result<void> addLanguage(collie::Object& localization, const Language& language);
Result<void> renameLanguage(collie::Object& localization, const std::string& from, const std::string& to);
// If it was the default, the first of the others takes its place.
void removeLanguage(collie::Object& localization, const std::string& name);

// --- Input ---

// The contexts of the "input" section: "default", "ui", and those of the project.
std::vector<std::string> contextNames(const collie::Object& input);
Result<void> addContext(collie::Object& input, const std::string& name);
// "default" and "ui" are built in, so they can be neither renamed nor removed.
Result<void> renameContext(collie::Object& input, const std::string& from, const std::string& to);
Result<void> removeContext(collie::Object& input, const std::string& name);
// The actions of a context, as in the project file. Those of the UI include what the project leaves as it is.
collie::Object actionsOf(const collie::Object& input, const std::string& context);
void setActionsOf(collie::Object& input, const std::string& context, collie::Object actions);

// Every input that can be bound to an action of a type, such as "key:Space". One half of a pair takes what a button
// does.
std::vector<std::string> inputNames(vizsla::ActionType type);
// What the user pressed or moved, for an action of a type. Empty if the events have nothing that fits.
std::optional<std::string> recordedInput(std::span<const newfoundland::PlatformEvent> events, vizsla::ActionType type);

}  // namespace mutt::shepherd
