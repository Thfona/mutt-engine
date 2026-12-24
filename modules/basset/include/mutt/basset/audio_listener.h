#pragma once

#include <cstdint>

#include "mutt/corgi/component.h"

namespace mutt::basset {

// Marks the object that hears positional sounds. Without one, the camera in use hears. See docs/specs/basset.md §6.1.
class AudioListener final : public corgi::Component {
public:
    // Counts up in each world. Of several listeners, the one with the highest number hears.
    std::uint64_t enabledAs() const { return enabledAs_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::Enable; }
    void OnEnable() override;

private:
    std::uint64_t enabledAs_ = 0;
};

}  // namespace mutt::basset
