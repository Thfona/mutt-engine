#include "mutt/shepherd/statistic_rows.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cctype>

#include "headless_editor.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/play_session.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

constexpr double frame = 1.0 / 60.0;

std::vector<std::string> labelsOf(const beagle::Statistics& statistics) {
    std::vector<std::string> labels;
    for (const StatisticRow& row : statisticRows(statistics)) {
        labels.push_back(row.label);
    }
    return labels;
}

}  // namespace

TEST_CASE("statistics are listed in a fixed order, with the phases of a frame last") {
    beagle::Statistics statistics;
    statistics.addTime("corgi/phase/Update", 0.001);
    statistics.add("mygame/enemies", 12);
    statistics.add("dalmatian/drawCalls", 3);
    statistics.addTime("greyhound/frame", 0.004);
    statistics.set("husky/memory", 3.5 * 1024 * 1024);
    statistics.endFrame();
    statistics.addTime("greyhound/frame", 0.002);
    statistics.endFrame();

    CHECK(labelsOf(statistics) ==
          std::vector<std::string>{"Frame time", "Draw calls", "Script memory", "enemies", "Update"});
    const auto rows = statisticRows(statistics);
    CHECK(rows[0].last == "2.00 ms");
    CHECK(rows[0].average == "3.00 ms");
    CHECK(rows[0].highest == "4.00 ms");
    CHECK(rows[1].average == "1.5");
    CHECK(rows[2].last == "3.5 MB");
    CHECK(rows[4].isPhase);
}

#if MUTT_DEV

TEST_CASE("the statistics of a running game count its objects, draw calls, and steps") {
    HeadlessEditor editor;
    const std::string_view body[] = {"Rigidbody", "BoxCollider"};
    REQUIRE(createObject(editor.document, "Crate", {}, {}, body).ok());
    const std::string_view camera[] = {"Camera"};
    REQUIRE(createObject(editor.document, "Camera", {}, {}, camera).ok());
    auto session = PlaySession::playScene(editor.engine.engine(), editor.document);
    REQUIRE(session.ok());
    const beagle::Statistics& statistics = (*session)->statistics();

    for (int i = 0; i < 4; ++i) {
        (*session)->update(frame);
        (*session)->draw();
    }

    CHECK(statistics.frameCount() == 3);  // the fourth ends when the next one begins
    CHECK(statistics.last("corgi/objects") == 2);
    CHECK(statistics.last("corgi/components") == 5);  // with the two transforms
    CHECK(statistics.last("greyhound/fixedSteps") == 1);
    CHECK(statistics.last("boxer/activeBodies") == 1);
    CHECK(statistics.last("husky/memory") > 0);
    const std::vector<std::string> labels = labelsOf(statistics);
    // A number without a name for people would show the name of a module.
    for (const std::string& label : labels) {
        CAPTURE(label);
        CHECK(std::isupper(static_cast<unsigned char>(label.front())));
    }
    for (const char* expected : {"Frame time", "Fixed steps", "Objects", "Components", "Active bodies", "Script memory",
                                 "Draw calls", "Sprites", "Texture pages", "Physics simulation", "Input", "Render"}) {
        CAPTURE(expected);
        CHECK(std::ranges::count(labels, expected) == 1);
    }
}

TEST_CASE("the time that a slow frame drops is counted") {
    HeadlessEditor editor;
    auto session = PlaySession::playScene(editor.engine.engine(), editor.document);
    REQUIRE(session.ok());
    (*session)->update(0.25);
    (*session)->update(frame);
    CHECK((*session)->statistics().last("greyhound/droppedTime") > 0.05);
}

TEST_CASE("a suspended game counts only its single steps") {
    HeadlessEditor editor;
    auto session = PlaySession::playScene(editor.engine.engine(), editor.document);
    REQUIRE(session.ok());
    (*session)->setSuspended(true);
    const auto run = [&] {
        for (int i = 0; i < 3; ++i) {
            (*session)->update(frame);
            (*session)->draw();
        }
    };
    run();
    CHECK((*session)->statistics().frameCount() == 0);
    (*session)->step();
    run();
    CHECK((*session)->statistics().frameCount() == 1);
}

TEST_CASE("the numbers of the editor and the game do not mix") {
    HeadlessEditor editor;
    beagle::Statistics own;
    const beagle::StatisticsScope scope(&own);
    auto session = PlaySession::playScene(editor.engine.engine(), editor.document);
    REQUIRE(session.ok());
    (*session)->update(frame);
    (*session)->draw();
    own.endFrame();
    CHECK(own.last("greyhound/fixedSteps") == 0);
}

#endif
