#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "mutt/corgi/world.h"
#include "mutt/papillon/layout.h"

namespace mutt::papillon {

// The elements of one active canvas, and where they are. Lengths are in UI units, with Y up.
class CanvasLayout {
public:
    static constexpr std::size_t none = static_cast<std::size_t>(-1);

    struct Node {
        Handle<corgi::GameObject> object{};
        // Empty for what the object lacks, or what is disabled.
        Handle<corgi::Component> rect{};
        Handle<corgi::Component> stack{};
        Handle<corgi::Component> image{};
        Handle<corgi::Component> text{};
        Handle<corgi::Component> control{};  // a UIButton or UITextField
        std::size_t parent = none;
        std::size_t firstChild = none;
        std::size_t nextSibling = none;
        Vec2 wanted{};  // before anything stretches
        Vec2 size{};
        Vec2 center{};  // from the centre of the parent
        // From the centre of the element to the picture.
        Affine2 matrix{};

        Rect box() const { return {-size.x * 0.5f, -size.y * 0.5f, size.x, size.y}; }
    };

    // For the editor, a canvas can be laid out on its own. It then does not matter whether it is active, and the objects
    // are not moved.
    explicit CanvasLayout(const Canvas& canvas, bool alone = false);

    Handle<corgi::GameObject> object() const { return object_; }
    // nullptr if it is gone.
    const Canvas* canvas(const corgi::World& world) const;
    // Parents first. The first one is the canvas itself, which covers the picture.
    std::span<const Node> nodes() const { return nodes_; }

    // Finds the elements again.
    void rebuild(corgi::World& world);
    // Whether something in the tree of the canvas may have changed since then.
    bool isOutdated(const corgi::World& world) const;
    // The size of the picture in pixels.
    void update(corgi::World& world, Vec2 picture);
    // The size of the canvas, and the matrix from its centre to the picture.
    void update(corgi::World& world, Vec2 size, const Affine2& matrix);
    // How a canvas fits a picture.
    static float scaleFor(const Canvas& canvas, Vec2 picture);

    bool isNew = true;
    // What was in focus last in this canvas.
    Handle<corgi::GameObject> lastFocus;

private:
    struct Inputs {
        Vec2 size;
        std::uint64_t revisions = 0;
        friend bool operator==(const Inputs&, const Inputs&) = default;
    };

    template <class T>
    Handle<corgi::Component> shownOn(const corgi::GameObject& object) const;
    void add(corgi::GameObject& object, std::size_t parent);
    void measure(const corgi::World& world, Node& node);
    void placeInStack(const corgi::World& world, const Node& node, const UIStack& stack);

    Handle<corgi::GameObject> object_;
    Handle<corgi::Component> canvas_;
    std::vector<Node> nodes_;
    Inputs inputs_;
    std::uint64_t treeRevision_ = 0;
    bool rebuilt_ = true;
    bool alone_ = false;
};

}  // namespace mutt::papillon
