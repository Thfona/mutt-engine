#pragma once

#include <optional>
#include <string>
#include <vector>

#include "mutt/dachshund/tileset.h"
#include "mutt/poodle/clip.h"
#include "mutt/shepherd/document.h"

// Editing the content of tilesets and animation clips. Each change is one undo step, and is written to the file at once.
// See docs/specs/shepherd.md §4.6 and §4.7.

namespace mutt::shepherd {

// How a file refers to an asset.
Result<collie::AssetReference> referenceTo(const Document& document, const std::string& path);

// --- Tilesets ---

using TilesetData = dachshund::Tileset::Decoded;
Result<TilesetData> readTileset(const Document& document, const std::string& path);
Result<void> changeTileset(Document& document, const std::string& path, std::string name, const TilesetData& data);
// Marks tiles as solid, one-way, or not solid, or gives them a shape. Their properties stay the same.
Result<void> setCollision(Document& document, const std::string& path, const std::vector<int>& tiles,
                          const dachshund::Tile& collision);
// Adds or changes a property of a tile, or removes it without a value.
Result<void> setTileProperty(Document& document, const std::string& path, int tile, const std::string& name,
                             std::optional<collie::Value> value);
// The smallest convex shape around the points, counterclockwise. Fewer than three points if there is no area. A tile
// can have at most eight, so a point that would be one too many is refused.
std::optional<std::vector<Vec2>> collisionShape(std::vector<Vec2> points);

// --- Clips ---

struct ClipData {
    struct Frame {
        Rect region;  // in pixels from the top left of the image
        double duration = 0.1;
        friend bool operator==(const Frame&, const Frame&) = default;
    };
    collie::AssetReference texture{};
    bool loop = false;
    std::vector<Frame> frames{};
};
Result<ClipData> readClip(const Document& document, const std::string& path);
Result<void> changeClip(Document& document, const std::string& path, std::string name, const ClipData& data);

// The parts of an image that is cut into equal ones, from the top left. A rest that is too small is left out.
std::vector<Rect> cutImage(dalmatian::PixelSize image, dalmatian::PixelSize part);
// Moves some of the frames, which are given by their numbers in order, in front of another one or to the end. Returns
// the number that the first of them has afterwards.
std::size_t moveFrames(std::vector<ClipData::Frame>& frames, const std::vector<std::size_t>& moved, std::size_t target);
// Which frame is shown at a time, like in the game.
std::size_t frameAt(const ClipData& clip, double time);

}  // namespace mutt::shepherd
