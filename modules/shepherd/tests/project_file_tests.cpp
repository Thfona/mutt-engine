#include <filesystem>
#include <fstream>

#include "headless_editor.h"
#include "mutt/shepherd/project_files.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

struct TemporaryFolder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("mutt-editor-" + Id64::random().toString());
    newfoundland::FileSystem files;
    TemporaryFolder() { std::filesystem::create_directories(path); }
    ~TemporaryFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::string text(const std::string& name) const { return (path / name).generic_string(); }
};

}  // namespace

TEST_CASE("a new project opens with a scene that saving leaves unchanged") {
    const TemporaryFolder temporary;
    const std::string folder = temporary.text("my game");
    REQUIRE(createProject(temporary.files, folder, "My \"Game\"").ok());
    CHECK(temporary.files.readText(folder + "/.gitignore").value() == ".mutt-cache/\n");
    CHECK(temporary.files.isFolder(folder + "/scripts"));

    HeadlessEditor editor({.projectFolder = folder});
    CHECK(editor.engine.engine().project().name == "My \"Game\"");
    REQUIRE(editor.document.open(editor.engine.engine().project().startScene).ok());
    CHECK(editor.component("Camera", "Camera"));
    CHECK(editor.text() == temporary.files.readText(folder + "/scenes/main.scene").value());
}

TEST_CASE("a project is not created where there is something already") {
    const TemporaryFolder temporary;
    std::ofstream(temporary.path / "notes.txt") << "mine";
    CHECK_FALSE(createProject(temporary.files, temporary.text(""), "Game").ok());
    CHECK_FALSE(createProject(temporary.files, temporary.text("notes.txt"), "Game").ok());
    CHECK_FALSE(createProject(temporary.files, temporary.text("new"), "  ").ok());
    CHECK(temporary.files.list(temporary.text("")).value().size() == 1);
}

TEST_CASE("recent projects are kept from new to old without repetition") {
    const TemporaryFolder temporary;
    RecentProjects projects;
    projects.load(temporary.files, temporary.text(""));
    CHECK(projects.list().empty());
    projects.add({"A", "C:/a"});
    projects.add({"B", "C:/b"});
    projects.add({"A2", "C:/a"});
    REQUIRE(projects.save(temporary.files, temporary.text("")).ok());

    RecentProjects loaded;
    loaded.load(temporary.files, temporary.text(""));
    CHECK(loaded.list() == std::vector<RecentProject>{{"A2", "C:/a"}, {"B", "C:/b"}});
    for (int i = 0; i < 30; ++i) {
        loaded.add({"X", std::to_string(i)});
    }
    CHECK(loaded.list().size() == RecentProjects::limit);
}

TEST_CASE("the state of a project is remembered, and nonsense is ignored") {
    const TemporaryFolder temporary;
    const std::string folder = temporary.text("");
    CHECK(loadProjectState(temporary.files, folder) == ProjectState{});
    ProjectState state;
    state.scene = "res://scenes/a.scene";
    state.viewPosition = {1.5f, -2.1f};
    state.viewHeight = 3.3f;
    state.showGrid = false;
    state.axes = HandleAxes::Object;
    state.snap = {true, 0.1f, 5.0f, 0.25f, 4.0f};
    REQUIRE(saveProjectState(temporary.files, folder, state).ok());
    CHECK(loadProjectState(temporary.files, folder) == state);

    std::ofstream(temporary.path / ".mutt-cache/editor.json")
        << R"({"format": "mutt.editor-state", "version": 1, "viewHeight": -1, "snapGrid": "x"})";
    CHECK(loadProjectState(temporary.files, folder) == ProjectState{});
    std::ofstream(temporary.path / ".mutt-cache/editor.json") << "broken";
    CHECK(loadProjectState(temporary.files, folder) == ProjectState{});
}

TEST_CASE("a project can be open in one editor at a time") {
    const TemporaryFolder temporary;
    auto first = lockProject(temporary.files, temporary.text(""));
    REQUIRE(first.ok());
    const auto second = lockProject(temporary.files, temporary.text(""));
    REQUIRE_FALSE(second.ok());
    CHECK(second.error().code() == ErrorCode::Unavailable);
    first->reset();
    CHECK(lockProject(temporary.files, temporary.text("")).ok());
}

TEST_CASE("a scene that another program changes is noticed once") {
    HeadlessEditor editor;
    editor.document.create();
    CHECK_FALSE(editor.document.isChangedOnDisk());
    REQUIRE(editor.document.saveAs("res://a.scene").ok());
    CHECK_FALSE(editor.document.isChangedOnDisk());

    const std::string path = editor.engine.projectFolder() + "/a.scene";
    const std::string mine = editor.text();
    std::string theirs = mine;
    theirs.replace(theirs.find("\"Camera\""), 8, "\"Somebody\"");
    const auto& files = editor.engine.engine().assets().files();
    REQUIRE(files.writeAtomic(path, std::string_view(theirs)).ok());
    CHECK(editor.document.isChangedOnDisk());

    SECTION("and can be loaded") {
        REQUIRE(editor.document.reload().ok());
        CHECK(editor.text() == theirs);
        CHECK_FALSE(editor.document.isChanged());
    }
    SECTION("or ignored, which leaves unsaved changes") {
        editor.document.keepOpenVersion();
        CHECK(editor.text() == mine);
        CHECK(editor.document.isChanged());
        REQUIRE(editor.document.save().ok());
        CHECK_FALSE(editor.document.isChanged());
    }
    CHECK_FALSE(editor.document.isChangedOnDisk());
}

TEST_CASE("modules that this program does not have are named") {
    HeadlessEditor editor({.files = {{"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Game",
        "modules": ["rocket_module"], "sections": {}})"}}});
    CHECK(editor.engine.engine().missingModules() == std::vector<std::string>{"rocket_module"});
}
