#include "mutt/dachshund/map_object.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mutt::dachshund {

collie::Var MapObject::get(const std::string& name) const {
    const auto found = std::ranges::find(properties, name, &MapProperty::name);
    if (found == properties.end()) {
        return {};
    }
    if (found->text) {
        return *found->text;
    }
    if (found->number) {
        constexpr double largest = 9007199254740992.0;  // up to here, every whole number has its own double
        const double number = *found->number;
        if (number == std::floor(number) && std::abs(number) <= largest) {
            return static_cast<std::int64_t>(number);
        }
        return number;
    }
    if (found->flag) {
        return *found->flag;
    }
    if (found->color) {
        return *found->color;
    }
    return found->object ? collie::Var(collie::ObjectRef{found->object.index, found->object.generation}) : collie::Var();
}

}  // namespace mutt::dachshund
