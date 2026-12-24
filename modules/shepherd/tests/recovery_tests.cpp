#include "mutt/shepherd/recovery.h"

#include <catch2/catch_test_macros.hpp>

#include "headless_editor.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/prefab_commands.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

struct RecoveryEditor : HeadlessEditor {
    RecoveryEditor() { REQUIRE(document.saveAs("res://main.scene").ok()); }

    const newfoundland::FileSystem& files() const { return document.engine().assets().files(); }
    std::string folder() const { return document.engine().project().folder; }
    void add(const char* name) { REQUIRE(createObject(document, name).ok()); }
    // Like the next start of the editor.
    std::optional<RecoveryCopy> left() const {
        auto copy = RecoveryFile(files(), folder()).read();
        REQUIRE(copy.ok());
        return std::move(copy).value();
    }

    RecoveryFile recovery{files(), folder()};
};

}  // namespace

TEST_CASE("unsaved files are copied with their time, and saved ones are not") {
    RecoveryEditor editor;
    REQUIRE(editor.recovery.write(editor.document, 100).ok());
    CHECK_FALSE(editor.left());

    editor.add("First");
    REQUIRE(editor.recovery.write(editor.document, 160).ok());
    auto copy = editor.left();
    REQUIRE(copy);
    CHECK(copy->scene == "res://main.scene");
    REQUIRE(copy->files.size() == 1);
    CHECK(copy->files[0].path == "res://main.scene");
    CHECK(copy->files[0].time == 160);
    CHECK(copy->files[0].text == editor.document.text().value());

    // The time says how old the content is.
    REQUIRE(editor.recovery.write(editor.document, 220).ok());
    CHECK(editor.left()->files[0].time == 160);

    REQUIRE(editor.document.save().ok());
    REQUIRE(editor.recovery.write(editor.document, 280).ok());
    CHECK_FALSE(editor.left());
}

TEST_CASE("recovered files open with unsaved changes, and their files stay as they are") {
    RecoveryEditor editor;
    editor.add("Tank");
    const Id64 tank = editor.document.scene().find("Tank")->fileId();
    const auto prefab = createPrefab(editor.document, tank, "res://");
    REQUIRE(prefab.ok());
    REQUIRE(editor.document.save().ok());
    const std::string saved = editor.document.text().value();
    editor.add("Late");
    REQUIRE(editor.document.openPrefab(prefab->path).ok());
    REQUIRE(createObject(editor.document, "Turret").ok());
    REQUIRE(editor.recovery.write(editor.document, 5).ok());
    const auto copy = editor.left();
    REQUIRE(copy);
    CHECK(copy->files.size() == 2);

    Document next(editor.document.engine());
    REQUIRE(next.recover(*copy).ok());
    CHECK(next.unsavedPaths() == std::vector<std::string>{"res://main.scene", prefab->path});
    CHECK_FALSE(next.isPrefab());
    CHECK(next.scene().find("Late"));
    CHECK_FALSE(next.isChangedOnDisk());
    CHECK(editor.files().readText(editor.folder() + "/main.scene").value() == saved);
    REQUIRE(next.openPrefab(prefab->path).ok());
    CHECK(next.scene().find("Turret"));
    REQUIRE(next.save().ok());
    REQUIRE(next.closePrefab().ok());
    CHECK(next.scene().find("Turret"));  // in the instance
    REQUIRE(next.save().ok());
    CHECK(next.unsavedPaths().empty());
}

TEST_CASE("a new scene is recovered without a path") {
    RecoveryEditor editor;
    editor.document.create();
    editor.add("Lost");
    REQUIRE(editor.recovery.write(editor.document, 5).ok());
    const auto copy = editor.left();
    REQUIRE(copy);

    Document next(editor.document.engine());
    REQUIRE(next.recover(*copy).ok());
    CHECK(next.path().empty());
    CHECK(next.isChanged());
    CHECK(next.scene().find("Lost"));
}

TEST_CASE("copies that cannot be opened are reported and can be set aside") {
    RecoveryEditor editor;
    editor.add("First");
    REQUIRE(editor.recovery.write(editor.document, 5).ok());

    RecoveryCopy broken = *editor.left();
    broken.files[0].text = "{";
    Document next(editor.document.engine());
    CHECK_FALSE(next.recover(broken).ok());
    CHECK_FALSE(next.isChanged());

    const auto aside = editor.recovery.setAside();
    REQUIRE(aside.ok());
    CHECK(editor.files().isFile(*aside));
    CHECK_FALSE(editor.left());

    REQUIRE(editor.files().writeAtomic(editor.folder() + "/.mutt-cache/recovery/unsaved.json", std::string_view("{")).ok());
    CHECK_FALSE(RecoveryFile(editor.files(), editor.folder()).read().ok());
}
