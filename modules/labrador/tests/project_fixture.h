#pragma once

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>
#include <string>

#include "mutt/basenji/assert.h"
#include "mutt/basenji/id.h"
#include "mutt/beagle/log.h"
#include "mutt/labrador/asset_manager.h"

// A project in a temporary folder, and a text asset type.

namespace mutt::labrador::test {

struct Text {
    static constexpr const char* assetTypeName = "Text";
    using Decoded = std::string;
    std::string text;
    std::vector<AssetRef<Text>> includes;
    AssetMemory memoryUse() const { return {.main = text.size()}; }
};

class TextLoader final : public AssetLoader<Text> {
public:
    std::atomic<int> decodes = 0;

    Result<std::string> decode(std::span<const std::byte> bytes, const collie::Value& settings) override {
        ++decodes;
        std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        if (text == "broken") {
            return Error(ErrorCode::InvalidData, "the text is broken");
        }
        if (const collie::Value* suffix = settings.asObject()->find("suffix")) {
            text += *suffix->asString();
        }
        return text;
    }
    // "mention <path>" only names another file.
    AssetReferences references(const std::string& text) const override {
        if (text.starts_with("include ")) {
            return {.assets = {{{}, text.substr(8)}}};
        }
        if (text.starts_with("mention ")) {
            return {.assets = {{{}, text.substr(8)}}, .contentsOnly = true};
        }
        return {};
    }
    // "include <path>" depends on another file.
    Result<std::unique_ptr<Text>> finalize(std::string decoded, LoadContext& context) override {
        auto text = std::make_unique<Text>();
        if (decoded.starts_with("include ")) {
            text->includes.push_back(context.load<Text>({{}, decoded.substr(8)}));
        }
        text->text = std::move(decoded);
        return text;
    }
};

struct Project {
    newfoundland::FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-assets-" + Id64::random().toString());
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    TextLoader* loader = nullptr;

    Project() {
        basenji::setMainThread();
        std::filesystem::create_directories(root);
        beagle::logger().addSink(log);
    }
    ~Project() {
        beagle::logger().removeSink(log.get());
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }

    std::string folder(const std::string& name = "game") const { return (root / name).generic_string(); }
    std::string file(const std::string& name) const { return folder() + "/" + name; }
    void write(const std::string& name, const std::string& text) const {
        const std::string path = file(name);
        REQUIRE(files.createFolder(path.substr(0, path.rfind('/'))).ok());
        REQUIRE(files.writeAtomic(path, text).ok());
    }
    std::unique_ptr<AssetManager> manager(const std::string& name = "game", JobSystem* jobs = nullptr) {
        auto assets = std::make_unique<AssetManager>(files, AssetFolders{folder(name), folder("user")}, jobs);
        auto textLoader = std::make_unique<TextLoader>();
        loader = textLoader.get();
        assets->addLoader<Text>("text", {".txt"}, std::move(textLoader));
        return assets;
    }
    std::unique_ptr<AssetManager> open(IndexSource source = IndexSource::Scan, const std::string& name = "game") {
        auto assets = manager(name);
        REQUIRE(assets->openIndex(source).ok());
        return assets;
    }
};

}  // namespace mutt::labrador::test
