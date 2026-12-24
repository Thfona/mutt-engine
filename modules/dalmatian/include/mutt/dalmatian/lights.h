#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "mutt/corgi/component.h"
#include "mutt/dalmatian/sprite_renderer.h"

// See docs/specs/dalmatian.md §7.11.

namespace mutt::dalmatian {

// The light that is everywhere.
class AmbientLight final : public corgi::Component {
public:
    Color color() const { return color_; }
    void setColor(Color color) { color_ = color; }
    float intensity() const { return intensity_; }
    void setIntensity(float intensity) { intensity_ = intensity; }
    // Counts up in each world. Of several, the one with the highest number is used.
    std::uint64_t enabledAs() const { return enabledAs_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::Enable; }
    void OnEnable() override;

private:
    Color color_;
    float intensity_ = 1.0f;
    std::uint64_t enabledAs_ = 0;
};

// A round light at the position of its object.
class PointLight final : public corgi::Component {
public:
    Color color() const { return color_; }
    void setColor(Color color) { color_ = color; }
    float intensity() const { return intensity_; }
    void setIntensity(float intensity) { intensity_ = intensity; }
    // In world units. The scale of the object does not change it.
    float radius() const { return radius_; }
    void setRadius(float radius) { radius_ = radius; }
    float falloff() const { return falloff_; }
    void setFalloff(float falloff) { falloff_ = falloff; }
    // The layers that it reaches. All of them if empty.
    std::vector<std::string> layers() const;
    void setLayers(const std::vector<std::string>& layers);
    const std::vector<LayerName>& layerNames() const { return layers_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }

private:
    Color color_;
    float intensity_ = 1.0f;
    float radius_ = 5.0f;
    float falloff_ = 1.0f;
    std::vector<LayerName> layers_;
};

}  // namespace mutt::dalmatian
