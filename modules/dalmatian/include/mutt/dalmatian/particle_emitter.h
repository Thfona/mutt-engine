#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mutt/basenji/handle.h"
#include "mutt/corgi/component.h"
#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/sprite_renderer.h"

namespace mutt::dalmatian {

enum class EmitterShape : std::uint8_t { Point, Circle, Box };
enum class ParticleSpace : std::uint8_t { World, Local };

// An emitter without looping has no particles left. Sent to its object.
struct ParticlesFinished {
    Handle<corgi::Component> emitter;
};

// Moves and draws many small sprites. The place of a particle follows from its age by a formula, so it does not depend on
// the frame rate. See docs/specs/dalmatian.md §7.8.
class ParticleEmitter final : public corgi::Component {
public:
    static constexpr int mostParticles = 10'000;
    static constexpr std::size_t mostColors = 8;

    // Squares are drawn without one.
    const labrador::AssetRef<Texture>& sprite() const { return sprite_; }
    void setSprite(labrador::AssetRef<Texture> sprite) { sprite_ = std::move(sprite); }
    // Parts of the image in pixels, one of which each particle picks. The whole image if empty.
    const std::vector<Rect>& regions() const { return regions_; }
    void setRegions(std::vector<Rect> regions) { regions_ = std::move(regions); }
    float rate() const { return rate_; }
    // The next particle is as near as before, in parts of the time between two.
    void setRate(float rate);
    int burst() const { return burst_; }
    void setBurst(int count) { burst_ = count; }
    float duration() const { return duration_; }
    void setDuration(float seconds);
    bool loop() const { return loop_; }
    void setLoop(bool loop) { loop_ = loop; }
    bool playOnStart() const { return playOnStart_; }
    void setPlayOnStart(bool play) { playOnStart_ = play; }
    int maxParticles() const { return maxParticles_; }
    void setMaxParticles(int count) { maxParticles_ = count; }
    EmitterShape shape() const { return shape_; }
    void setShape(EmitterShape shape) { shape_ = shape; }
    Vec2 shapeSize() const { return shapeSize_; }
    void setShapeSize(Vec2 size) { shapeSize_ = size; }

    // The lowest and the highest value, between which each particle picks one.
    Vec2 lifetime() const { return lifetime_; }
    void setLifetime(Vec2 seconds);
    Vec2 speed() const { return speed_; }
    void setSpeed(Vec2 speed) { speed_ = speed; }
    Vec2 size() const { return size_; }
    void setSize(Vec2 size) { size_ = size; }
    Vec2 rotation() const { return rotation_; }
    void setRotation(Vec2 degrees) { rotation_ = degrees; }
    Vec2 spin() const { return spin_; }
    void setSpin(Vec2 degrees) { spin_ = degrees; }

    float direction() const { return direction_; }
    void setDirection(float degrees) { direction_ = degrees; }
    float spread() const { return spread_; }
    void setSpread(float degrees) { spread_ = degrees; }
    Vec2 gravity() const { return gravity_; }
    void setGravity(Vec2 gravity) { gravity_ = gravity; }
    float drag() const { return drag_; }
    void setDrag(float drag);
    Vec2 sizeOverLife() const { return sizeOverLife_; }
    void setSizeOverLife(Vec2 factors) { sizeOverLife_ = factors; }
    const std::vector<Color>& colors() const { return colors_; }
    Result<void> setColors(std::vector<Color> colors);
    ParticleSpace space() const { return space_; }
    // Removes all particles, because their places would mean something else.
    void setSpace(ParticleSpace space);
    // Of a material, if there is one, unless this is Add.
    Blend blend() const { return blend_; }
    void setBlend(Blend blend) { blend_ = blend; }
    // 0 picks another one each time.
    std::int64_t seed() const { return seed_; }
    void setSeed(std::int64_t seed) { seed_ = seed; }

    const std::string& layer() const { return layer_.name(); }
    void setLayer(std::string layer) { layer_.set(std::move(layer)); }
    const LayerName& layerName() const { return layer_; }
    int order() const { return order_; }
    void setOrder(int order) { order_ = order; }
    Vec2 sortOffset() const { return sortOffset_; }
    void setSortOffset(Vec2 offset) { sortOffset_ = offset; }
    const labrador::AssetRef<MaterialAsset>& material() const { return material_.asset(); }
    void setMaterial(labrador::AssetRef<MaterialAsset> material) { material_.setAsset(std::move(material)); }
    Result<void> setValue(const std::string& name, const collie::Var& value) { return material_.setValue(name, value); }
    void clearValues() { material_.clearValues(); }

    // Starts from the beginning. Particles that exist live on.
    void play();
    void stop();
    // Adds particles in this frame.
    void emit(int count);
    void clear();
    // Whether it emits, or has particles.
    bool isAlive() const { return starting_ || emitting_ || wanted_ > 0 || !particles_.empty(); }
    std::size_t particleCount() const { return particles_.size(); }

    // Lets time pass. alpha is where between the last two fixed steps the object is.
    void advance(float seconds, float alpha);
    // Sends ParticlesFinished if the last particle has gone.
    void sendEvents();
    // Adds one sprite for each particle to the empty list. Returns the box around all of them.
    Rect draw(const Texture* texture, const Affine2& matrix, std::vector<SpriteInstance>& sprites) const;
    const MaterialChoice& materialChoice() const { return material_; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::Start; }
    void OnStart() override;

private:
    struct Particle {
        // In the space of the object if they are local, otherwise in the world.
        Vec2 position;
        Vec2 velocity;
        double birth = 0.0;
        float lifetime = 1.0f;
        float size = 1.0f;
        float rotation = 0.0f;  // in degrees
        float spin = 0.0f;
        std::uint32_t choice = 0;  // of the region
        double death() const { return birth + static_cast<double>(lifetime); }
    };
    void rollDice();
    void emitUntilNow(const Affine2& matrix, float seconds);
    void add(double birth, const Affine2& matrix);

    labrador::AssetRef<Texture> sprite_;
    std::vector<Rect> regions_;
    float rate_ = 10.0f;
    int burst_ = 0;
    float duration_ = 1.0f;
    bool loop_ = true;
    bool playOnStart_ = true;
    int maxParticles_ = 500;
    EmitterShape shape_ = EmitterShape::Point;
    Vec2 shapeSize_{1, 1};
    Vec2 lifetime_{1, 1};
    Vec2 speed_{1, 1};
    Vec2 size_{0.25f, 0.25f};
    Vec2 rotation_;
    Vec2 spin_;
    float direction_ = 90.0f;
    float spread_ = 30.0f;
    Vec2 gravity_;
    float drag_ = 0.0f;
    Vec2 sizeOverLife_{1, 1};
    std::vector<Color> colors_{Color::white()};
    ParticleSpace space_ = ParticleSpace::World;
    Blend blend_ = Blend::Alpha;
    std::int64_t seed_ = 0;
    LayerName layer_;
    int order_ = 0;
    Vec2 sortOffset_;
    MaterialChoice material_;

    std::vector<Particle> particles_;  // from the oldest to the newest
    double time_ = 0.0;
    double start_ = 0.0;
    double nextParticle_ = 0.0;
    double nextBurst_ = 0.0;
    mutable std::vector<SpriteInstance> pictures_;  // one for each region, only used in draw
    std::vector<double> deaths_;         // of all particles, as a heap with the next one at the front
    std::optional<std::uint64_t> dice_;  // made of the seed
    std::uint64_t number_ = 0;           // of the next particle, which decides what it picks
    int wanted_ = 0;                     // by emit
    bool starting_ = false;
    bool emitting_ = false;
    bool wasAlive_ = false;
    Vec2 lastPosition_;
    std::uint32_t teleports_ = 0;
};

}  // namespace mutt::dalmatian
