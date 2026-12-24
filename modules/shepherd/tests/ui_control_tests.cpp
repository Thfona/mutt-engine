#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "mutt/corgi/component.h"
#include "mutt/corgi/module.h"
#include "mutt/shepherd/editor_module.h"
#include "mutt/shepherd/object_commands.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Catch::Approx;
using collie::Attr;

namespace {

struct DamageRange {
    float low = 1.0f;
    float high = 2.0f;
};

class Weapon final : public corgi::Component {
public:
    DamageRange damage;
    std::vector<DamageRange> bonuses;
    float angle = 0.0f;
    float other = 0.0f;
};

class WeaponModule final : public corgi::Module {
public:
    std::string_view name() const override { return "weapons"; }
    void registerTypes(collie::TypeRegistry& registry) override {
        registry.struct_<DamageRange>("DamageRange").property("low", &DamageRange::low).property("high", &DamageRange::high);
        registry.component<Weapon>("Weapon")
            .property("damage", &Weapon::damage)
            .property("bonuses", &Weapon::bonuses)
            .property("angle", &Weapon::angle, Attr::control("angle"))
            .property("other", &Weapon::other, Attr::control("nobody made this one"));
    }
};

class WeaponEditor final : public EditorModule {
public:
    void registerControls(PropertyControls& controls) override {
        controls.add<DamageRange>([](PropertyEdit& edit) {
            if (ImGui::Button("Double damage")) {
                auto range = edit.get<DamageRange>();
                range.low *= 2.0f;
                range.high *= 2.0f;
                edit.set(range);
            }
        });
        controls.add("angle", [](PropertyEdit& edit) {
            if (ImGui::Button(edit.isMixed() ? "Mixed angles" : "Quarter turn")) {
                edit.set(edit.get<float>() + 90.0f);
            }
        });
    }
};

EditorHost host() {
    return {.modules = [] {
                std::vector<std::unique_ptr<corgi::Module>> modules;
                modules.push_back(std::make_unique<WeaponModule>());
                return modules;
            },
            .editorModules = [] {
                std::vector<std::unique_ptr<EditorModule>> modules;
                modules.push_back(std::make_unique<WeaponEditor>());
                return modules;
            }};
}

struct WeaponUi : UiDriver {
    WeaponUi() { start(makeProject(), host()); }

    Id64 create(const char* name) {
        const std::string_view components[] = {"Weapon"};
        const auto created = createObject(document(), name, {}, {}, components);
        REQUIRE(created.ok());
        frames(3);
        return *created;
    }
    Weapon& weapon(Id64 id) { return *document().find(id)->getComponent<Weapon>(); }
};

}  // namespace

TEST_CASE("a control of a game changes every property of its type, with undo") {
    WeaponUi ui;
    const Id64 sword = ui.create("Sword");
    ui.session().selection.set({sword});
    ui.frames(3);
    ui.click("Double damage", "Inspector");
    ui.frames(2);
    CHECK(ui.weapon(sword).damage.high == Approx(4.0f));
    ui.key(ImGuiMod_Ctrl | ImGuiKey_Z);
    CHECK(ui.weapon(sword).damage.high == Approx(2.0f));

    // Also inside a list.
    ui.click("Add", "Inspector");
    ui.frames(3);
    REQUIRE(ui.weapon(sword).bonuses.size() == 1);
    ui.clickLast("Double damage", "Inspector");
    ui.frames(2);
    CHECK(ui.weapon(sword).bonuses[0].low == Approx(2.0f));
    CHECK(ui.weapon(sword).damage.low == Approx(1.0f));
}

TEST_CASE("a control with a name is used where a property asks for it, for all selected objects") {
    WeaponUi ui;
    const Id64 sword = ui.create("Sword");
    const Id64 bow = ui.create("Bow");
    ui.session().selection.set({sword});
    ui.frames(3);
    ui.click("Quarter turn", "Inspector");
    ui.frames(2);
    CHECK(ui.weapon(sword).angle == Approx(90.0f));
    CHECK(ui.weapon(bow).angle == Approx(0.0f));

    ui.session().selection.set({sword, bow});
    ui.frames(3);
    ui.click("Mixed angles", "Inspector");
    ui.frames(2);
    CHECK(ui.weapon(sword).angle == Approx(90.0f));
    CHECK(ui.weapon(bow).angle == Approx(90.0f));
    // The usual control is there if nobody made the one that is asked for.
    CHECK(ui.has("##number", "Inspector"));
}
