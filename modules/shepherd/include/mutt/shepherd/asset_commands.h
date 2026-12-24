#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/dalmatian/shader.h"
#include "mutt/shepherd/document.h"

// Commands of the Assets panel. Each is one undo step, and changes the files at once. Paths are those of assets or
// folders, such as res://sprites/hero.png, and res:// is the project folder. See docs/specs/shepherd.md §4.5.

namespace mutt::shepherd {

// The last part of a path, such as "hero.png", and what comes before it, such as "res://sprites".
std::string nameOf(std::string_view path);
std::string folderOf(std::string_view path);
// A path inside a folder.
std::string pathIn(std::string_view folder, std::string_view name);
// Whether a path is a folder or in it.
bool isIn(std::string_view path, std::string_view folder);

// Names must work on every system that Mutt supports.
Result<void> checkFileName(std::string_view name);

// Every scene, asset, and script that refers to one of these assets, or to something in one of these folders. Scripts
// count if they contain the path. The open scene counts as it is now, and without a file it is called "". The project
// file is res://project.mutt. Sorted by path. A path that does not exist any more is found by what it was called.
std::vector<std::string> findUses(const Document& document, std::span<const std::string> paths);

struct MissingAsset {
    std::string path;  // or the ID, if the file gives no path
    std::string user;
    friend bool operator==(const MissingAsset&, const MissingAsset&) = default;
};
// References in all scenes and assets that lead nowhere. Each is listed once for each file.
std::vector<MissingAsset> findMissing(const Document& document);

// --- Moving and deleting ---

// Puts files and folders into a folder. References keep working, except for paths that are written in the code of
// scripts. Those scripts are returned.
Result<std::vector<std::string>> moveAssets(Document& document, std::span<const std::string> paths,
                                            const std::string& folder);
// Without an extension, the old one is kept. Another one is refused.
Result<std::vector<std::string>> renameAsset(Document& document, const std::string& path, std::string name);
// Moves files and folders to the trash. Refused for the open scene.
Result<void> deleteAssets(Document& document, std::span<const std::string> paths);
// Deletes what has been in the trash for more than 30 days. The time is in seconds since 1970.
void emptyTrash(const newfoundland::FileSystem& files, const std::string& projectFolder, std::int64_t now);

// A new name for a folder in the trash. It says when it was made.
std::string newTrashName();
// Writes a new file into the trash, and returns the command that moves it to its place. Refused if there is something.
Result<Command> stageFile(const Document& document, const std::string& path, std::string_view text);

// --- Creating. Each returns the new path ---

Result<std::string> createFolder(Document& document, const std::string& folder, const std::string& name);
// The extension is added if it is missing.
Result<std::string> createScene(Document& document, const std::string& folder, std::string name);
Result<std::string> createScript(Document& document, const std::string& folder, std::string name);
// Both cut an image into equal parts. A clip shows each part that fits into the image for a tenth of a second.
Result<std::string> createTileset(Document& document, const std::string& folder, std::string name,
                                  const std::string& image, dalmatian::PixelSize tile);
Result<std::string> createClip(Document& document, const std::string& folder, std::string name,
                               const std::string& image, dalmatian::PixelSize frame);
// Animation states that begin with one, which shows this clip and is named after it.
Result<std::string> createStates(Document& document, const std::string& folder, std::string name,
                                 const std::string& clip);

// The texts of one language, without any yet.
Result<std::string> createStrings(Document& document, const std::string& folder, std::string name);
// A shader that shows the image, or the picture of the world, as it is.
Result<std::string> createShader(Document& document, const std::string& folder, std::string name,
                                 dalmatian::ShaderKind kind);
Result<std::string> createMaterial(Document& document, const std::string& folder, std::string name,
                                   const std::string& shader);

struct Imported {
    std::vector<std::string> paths;
    // Files of a kind that the engine cannot use, which were left out.
    std::vector<std::string> skipped;
};
// Copies files and folders of other programs into a folder of the project. They get another name if theirs is taken.
Result<Imported> importFiles(Document& document, std::span<const std::string> files, const std::string& folder);

// --- Settings ---

// The import settings of an asset. Properties with their default values can be left out.
Result<void> changeSettings(Document& document, const std::string& path, collie::Object settings);

}  // namespace mutt::shepherd
