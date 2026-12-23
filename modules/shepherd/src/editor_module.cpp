#include "mutt/shepherd/editor_module.h"

namespace mutt::shepherd {

const PropertyControl* PropertyControls::find(const collie::Property& property, const collie::PropertyType& type) const {
    if (!property.control.empty()) {
        if (const auto named = byName_.find(property.control); named != byName_.end()) {
            return &named->second;
        }
    }
    const bool registered = type.kind == collie::Kind::Struct || type.kind == collie::Kind::Enum;
    if (registered && type.type) {
        if (const auto typed = byType_.find(type.type->cppType); typed != byType_.end()) {
            return &typed->second;
        }
    }
    return nullptr;
}

}  // namespace mutt::shepherd
