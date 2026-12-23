#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "mutt/collie/value.h"
#include "mutt/shepherd/document.h"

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
// Together with what refers to it. The last layer has to stay.
Result<void> removeLayer(collie::Object& section, const std::string& name);
// Whether two layers of the physics section interact.
bool layersInteract(const collie::Object& physics, std::string_view a, std::string_view b);
void setLayersInteract(collie::Object& physics, const std::string& a, const std::string& b, bool interact);

}  // namespace mutt::shepherd
