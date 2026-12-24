#pragma once

#include <optional>
#include <string>
#include <vector>

#include "mutt/collie/registry.h"
#include "mutt/dachshund/tileset.h"
#include "mutt/poodle/clip.h"
#include "mutt/poodle/states.h"
#include "mutt/shepherd/document.h"

// Editing the content of tilesets and animation clips. Each change is one undo step, and is written to the file at once.
// See docs/specs/shepherd.md §4.6 and §4.7.

namespace mutt::shepherd {

// How a file refers to an asset.
Result<collie::AssetReference> referenceTo(const Document& document, const std::string& path);
// Where an asset is now, even if it was moved.
std::string currentPath(const Document& document, const collie::AssetReference& reference);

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
        std::string event{};  // sent when the frame begins. Empty for none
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

// --- Animation states ---

using StatesData = poodle::AnimationStates::Decoded;
Result<StatesData> readStates(const Document& document, const std::string& path);
Result<void> changeStates(Document& document, const std::string& path, std::string name, const StatesData& data);

// These keep everything that refers to parameters and states by number correct.
// A parameter that a condition or a speed uses can only be removed together with it, so this is refused.
Result<void> removeParameter(StatesData& data, std::size_t parameter);
// Another kind starts at 0, false, or not set. Conditions get a comparison that suits it, and speeds that need a number
// stop following it.
void setParameterKind(StatesData& data, std::size_t parameter, poodle::AnimationStates::Parameter::Kind kind);
// Together with its transitions. The last state has to stay.
Result<void> removeState(StatesData& data, std::size_t state);

// --- Texts ---

// Each of these changes files of the type StringTable, which together have one text for each language. An empty text
// counts as missing, and is left out of the file, unless no other file has its key.
Result<void> changeText(Document& document, const std::vector<std::string>& files, const std::string& file,
                        const std::string& key, const std::string& text);
// The key goes into the first file, without a text.
Result<void> addText(Document& document, const std::vector<std::string>& files, const std::string& key);
// What uses the key is not changed.
Result<void> renameText(Document& document, const std::vector<std::string>& files, const std::string& from,
                        const std::string& to);
Result<void> removeText(Document& document, const std::vector<std::string>& files, const std::string& key);

// --- Materials ---

// A material as a list of properties, for the controls of the Inspector: "shader", "blend", and for each input of the
// shader one such as "values.amount" or "textures.noise". Those that are missing have their default.
struct MaterialForm {
    collie::TypeInfo type;
    collie::Object data;
    // Whether the inputs of the shader are known. They are not if it has a mistake.
    bool hasInputs = false;
};
Result<MaterialForm> readMaterial(const Document& document, const std::string& path);
// With another shader, the values and textures that it does not have are left out.
Result<void> changeMaterial(Document& document, const std::string& path, const collie::Object& data);

}  // namespace mutt::shepherd
