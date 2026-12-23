#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

TEST_CASE("an event reaches only its subscribers, before emit returns") {
    Fixture f;
    Recorder* a = f.add("a");
    Recorder* b = f.add("b");
    f.frame();
    std::vector<int> received;
    f.world->events().subscribe<Ping>(*a, [&](const Ping& ping) { received.push_back(ping.number); });
    a->gameObject().events().subscribe<Ping>(*b, [&](const Ping& ping) { received.push_back(-ping.number); });

    f.world->events().emit(Ping{1});
    CHECK(received == std::vector{1});
    a->gameObject().events().emit(Ping{2});
    CHECK(received == std::vector{1, -2});
    f.world->events().emit(Pong{3, {}});
    CHECK(received.size() == 2);
}

TEST_CASE("events caused by an event are delivered after it, in the order they were emitted") {
    Fixture f;
    Recorder* a = f.add("a");
    Recorder* b = f.add("b");
    f.frame();
    Lines order;
    f.world->events().subscribe<Ping>(*a, [&](const Ping& ping) {
        order.push_back("a" + std::to_string(ping.number));
        if (ping.number == 1) {
            f.world->events().emit(Ping{2});
            a->gameObject().events().emit(Ping{3});
        }
    });
    f.world->events().subscribe<Ping>(*b, [&](const Ping& p) { order.push_back("b" + std::to_string(p.number)); });
    a->gameObject().events().subscribe<Ping>(*b, [&](const Ping& p) { order.push_back("o" + std::to_string(p.number)); });
    f.world->events().emit(Ping{1});
    CHECK(order == Lines{"a1", "b1", "a2", "b2", "o3"});
}

TEST_CASE("events that cause themselves stop at the limit") {
    Fixture f;
    Recorder* a = f.add("a");
    f.frame();
    int count = 0;
    f.world->events().subscribe<Ping>(*a, [&](const Ping&) {
        ++count;
        f.world->events().emit(Ping{});
    });
    f.world->events().emit(Ping{});
    CHECK(count == 33);
    CHECK(f.log->contains("the event Ping was dropped"));
}

TEST_CASE("a subscriber destroyed or disabled during dispatch receives nothing more") {
    Fixture f;
    Recorder* a = f.add("a");
    Recorder* b = f.add("b");
    Recorder* c = f.add("c");
    f.frame();
    int count = 0;
    Subscription first = f.world->events().subscribe<Ping>(*a, [&](const Ping&) {
        b->gameObject().destroy();
        c->setEnabled(false);
    });
    f.world->events().subscribe<Ping>(*b, [&](const Ping&) { ++count; });
    f.world->events().subscribe<Ping>(*c, [&](const Ping&) { ++count; });
    f.world->events().emit(Ping{});
    CHECK(count == 0);
    first.cancel();
    f.frame();
    f.world->events().emit(Ping{});
    CHECK(count == 0);
    c->setEnabled(true);
    f.world->events().emit(Ping{});
    CHECK(count == 1);
}

TEST_CASE("a subscriber added during dispatch first receives the next event") {
    Fixture f;
    Recorder* a = f.add("a");
    f.frame();
    int count = 0;
    Subscription first = f.world->events().subscribe<Ping>(*a, [&](const Ping&) {
        for (int i = 0; i < 100; ++i) {
            f.world->events().subscribe<Ping>(*a, [&](const Ping&) { ++count; });
        }
    });
    f.world->events().emit(Ping{});
    CHECK(count == 0);
    first.cancel();
    f.world->events().emit(Ping{});
    CHECK(count == 100);
}

TEST_CASE("typed and dynamic subscribers receive the same event") {
    Fixture f;
    Recorder* a = f.add("a");
    f.frame();
    std::int64_t dynamic = 0;
    int typed = 0;
    REQUIRE(f.world->events()
                .subscribe(*a, "Ping",
                           [&](const collie::VarStruct& fields) { dynamic = *fields.find("number")->get<std::int64_t>(); })
                .ok());
    f.world->events().subscribe<Ping>(*a, [&](const Ping& ping) { typed = ping.number; });
    f.world->events().emit(Ping{4});
    CHECK(dynamic == 4);
    REQUIRE(f.world->events().emit("Ping", {{{"number", std::int64_t{5}}}}).ok());
    CHECK(typed == 5);
    CHECK(dynamic == 5);
}

TEST_CASE("events defined by scripts check their name and fields") {
    Fixture f;
    Recorder* a = f.add("a");
    f.frame();
    auto& dispatcher = f.world->eventDispatcher();
    REQUIRE(dispatcher.define("SwitchPressed", {"count"}).ok());
    CHECK(dispatcher.define("SwitchPressed", {"count"}).ok());
    CHECK_FALSE(dispatcher.define("SwitchPressed", {"other"}).ok());
    CHECK_FALSE(dispatcher.define("Ping", {"number"}).ok());

    int received = 0;
    REQUIRE(f.world->events().subscribe(*a, "SwitchPressed", [&](const collie::VarStruct&) { ++received; }).ok());
    CHECK(f.world->events().emit("SwitchPressed", {{{"count", 1.0}}}).ok());
    CHECK(received == 1);
    CHECK_FALSE(f.world->events().emit("SwitchPressed", {{{"wrong", 1.0}}}).ok());
    CHECK_FALSE(f.world->events().emit("Undefined", {}).ok());
}
