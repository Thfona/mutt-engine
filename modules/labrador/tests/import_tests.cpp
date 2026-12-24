#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <thread>

#include "project_fixture.h"

using namespace mutt;
using namespace mutt::labrador;
using namespace mutt::labrador::test;

namespace {

struct Dish {
    static constexpr const char* assetTypeName = "Dish";
    using Decoded = std::string;
    std::string text;
};

std::string textOf(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}
std::vector<std::byte> bytesOf(const std::string& text) {
    const auto bytes = std::as_bytes(std::span(text));
    return {bytes.begin(), bytes.end()};
}

// "use <path>" puts the content of another file in its place. An imported dish begins with "cooked".
class DishLoader final : public AssetLoader<Dish> {
public:
    explicit DishLoader(int version) : version_(version) {}
    std::atomic<int> imports = 0;

    int importVersion() const override { return version_; }
    Result<std::vector<std::byte>> import(std::span<const std::byte> bytes, const collie::Value& settings,
                                          ImportContext& context) override {
        ++imports;
        std::string text = textOf(bytes);
        if (text.starts_with("use ")) {
            MUTT_TRY_ASSIGN(const auto other, context.read(text.substr(4)));
            text = textOf(other);
        }
        if (text == "burnt") {
            return Error(ErrorCode::InvalidData, "it is burnt");
        }
        const collie::Value* salt = settings.asObject()->find("salt");
        return bytesOf("cooked " + text + (salt ? " with salt" : ""));
    }
    Result<std::vector<std::byte>> forGames(std::vector<std::byte> imported) override {
        return bytesOf(textOf(imported) + " to go");
    }
    Result<std::string> decode(std::span<const std::byte> bytes, const collie::Value&) override {
        return textOf(bytes);
    }
    Result<std::unique_ptr<Dish>> finalize(std::string decoded, LoadContext&) override {
        return std::make_unique<Dish>(Dish{std::move(decoded)});
    }

private:
    int version_;
};

struct Kitchen : Project {
    DishLoader* dishes = nullptr;

    std::unique_ptr<AssetManager> cook(IndexSource source = IndexSource::Scan, int version = 1,
                                       JobSystem* jobs = nullptr) {
        auto assets = manager("game", jobs);
        auto dishLoader = std::make_unique<DishLoader>(version);
        dishes = dishLoader.get();
        assets->addLoader<Dish>("dish", {".dish"}, std::move(dishLoader));
        REQUIRE(assets->openIndex(source).ok());
        return assets;
    }
    std::string cached() const {
        const auto list = files.list(file(".mutt-cache/imported")).value();
        REQUIRE(list.size() == 1);
        return file(".mutt-cache/imported/" + list.front().name);
    }
};

}  // namespace

TEST_CASE("an asset is imported once, and then comes from the cache") {
    Kitchen kitchen;
    kitchen.write("soup.dish", "soup");

    CHECK(kitchen.cook()->load<Dish>("res://soup.dish")->text == "cooked soup");
    CHECK(kitchen.dishes->imports == 1);

    CHECK(kitchen.cook()->load<Dish>("res://soup.dish")->text == "cooked soup");
    CHECK(kitchen.dishes->imports == 0);
}

TEST_CASE("an asset is imported again after a change of its file, its settings, or its loader") {
    Kitchen kitchen;
    kitchen.write("soup.dish", "soup");
    kitchen.cook()->load<Dish>("res://soup.dish");

    SECTION("the file") {
        kitchen.write("soup.dish", "stew");
        CHECK(kitchen.cook()->load<Dish>("res://soup.dish")->text == "cooked stew");
    }
    SECTION("the settings") {
        const auto assets = kitchen.cook();
        collie::Object settings;
        settings.set("salt", true);
        REQUIRE(assets->writeSettings("res://soup.dish", settings).ok());
        CHECK(assets->load<Dish>("res://soup.dish")->text == "cooked soup with salt");
    }
    SECTION("the loader") {
        CHECK(kitchen.cook(IndexSource::Scan, 2)->load<Dish>("res://soup.dish")->text == "cooked soup");
    }
    CHECK(kitchen.dishes->imports == 1);
    // The cache has one file for each asset, however often it changes.
    kitchen.cached();
}

TEST_CASE("a damaged cache is replaced") {
    Kitchen kitchen;
    kitchen.write("soup.dish", "soup");
    kitchen.cook()->load<Dish>("res://soup.dish");
    const std::string path = kitchen.cached();
    const std::string text = kitchen.files.readText(path).value();

    const std::string damage = GENERATE(std::string(), std::string("MUTTIMPT"), std::string("cut"));
    REQUIRE(kitchen.files.writeAtomic(path, damage == "cut" ? text.substr(0, text.size() - 2) : damage).ok());

    CHECK(kitchen.cook()->load<Dish>("res://soup.dish")->text == "cooked soup");
    CHECK(kitchen.dishes->imports == 1);
    CHECK(kitchen.files.readText(path).value() == text);
}

TEST_CASE("an asset follows the other files that it is imported from") {
    Kitchen kitchen;
    kitchen.write("soup.dish", "use res://stock.part");
    kitchen.write("stock.part", "beef");
    const auto assets = kitchen.cook();
    const auto soup = assets->load<Dish>("res://soup.dish");
    CHECK(soup->text == "cooked beef");

    SECTION("a change") {
        kitchen.write("stock.part", "leek");
        CHECK(assets->refresh().loaded == std::vector<std::string>{"res://soup.dish"});
        CHECK(soup->text == "cooked leek");
    }
    SECTION("a mistake, which keeps the last version that worked") {
        kitchen.write("stock.part", "burnt");
        CHECK(assets->refresh().loaded.empty());
        CHECK(soup->text == "cooked beef");
        kitchen.write("stock.part", "turnip");
        assets->refresh();
        CHECK(soup->text == "cooked turnip");
    }
    SECTION("a change while the project was closed") {
        kitchen.write("stock.part", "leek");
        CHECK(kitchen.cook()->load<Dish>("res://soup.dish")->text == "cooked leek");
    }
}

TEST_CASE("an asset is imported once a file that it needs appears") {
    Kitchen kitchen;
    kitchen.write("soup.dish", "use res://stock.part");
    const auto assets = kitchen.cook();
    const auto soup = assets->load<Dish>("res://soup.dish");
    CHECK_FALSE(soup);

    kitchen.write("stock.part", "beef");
    assets->refresh();

    REQUIRE(soup);
    CHECK(soup->text == "cooked beef");
}

TEST_CASE("assets are imported in the background") {
    Kitchen kitchen;
    kitchen.write("soup.dish", "use res://stock.part");
    kitchen.write("stock.part", "beef");
    JobSystem jobs(2);
    const auto assets = kitchen.cook(IndexSource::Scan, 1, &jobs);

    const std::vector<std::string> paths{"res://soup.dish"};
    const auto load = assets->loadAsync(paths);
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!load->isReady() && std::chrono::steady_clock::now() < end) {
        assets->updateLoading();
        std::this_thread::yield();
    }

    REQUIRE(load->isReady());
    const auto soup = assets->load<Dish>("res://soup.dish");
    CHECK(soup->text == "cooked beef");
    CHECK(kitchen.dishes->imports == 1);
    kitchen.write("stock.part", "leek");
    assets->refresh();
    CHECK(soup->text == "cooked leek");
}

TEST_CASE("an exported game loads what was imported for it") {
    Kitchen kitchen;
    kitchen.write("soup.dish", "soup");
    kitchen.write("note.txt", "text");
    {
        const auto assets = kitchen.cook();
        const auto game = assets->importForGame("res://soup.dish");
        REQUIRE(game.ok());
        REQUIRE(game->has_value());
        CHECK_FALSE(assets->importForGame("res://note.txt")->has_value());
        REQUIRE(kitchen.files.writeAtomic(kitchen.file("soup.dish"), std::span<const std::byte>(**game)).ok());
    }
    REQUIRE(kitchen.files.removeAll(kitchen.file(".mutt-cache/imported")).ok());

    CHECK(kitchen.cook(IndexSource::Saved)->load<Dish>("res://soup.dish")->text == "cooked soup to go");
    CHECK(kitchen.dishes->imports == 0);
}
