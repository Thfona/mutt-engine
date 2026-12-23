#include <catch2/catch_test_macros.hpp>

#include "mutt/collie/registry.h"

using namespace mutt;
using namespace mutt::collie;

namespace {

struct Hit {
    Vec2 point;
    float distance = 0;
};
struct Options {
    std::vector<std::string> layers;
    bool includeTriggers = false;
};
struct NotRegistered {
    int value = 0;
};

class Service : public Reflected {
public:
    int calls = 0;

    std::optional<Hit> raycast(Vec2 from, Vec2 to, std::optional<Options> options) {
        ++calls;
        if (options && options->includeTriggers) {
            return Hit{to, 1};
        }
        return from == to ? std::nullopt : std::optional(Hit{from, 2});
    }
    Result<int> fail(int) { return Error(ErrorCode::NotFound, "nothing there"); }
    std::tuple<int, int> cell(Vec2 p) const { return {static_cast<int>(p.x), static_cast<int>(p.y)}; }
    void reset() { calls = 0; }
};

void registerAll(TypeRegistry& registry) {
    registry.struct_<Hit>("Hit").property("point", &Hit::point).property("distance", &Hit::distance);
    registry.struct_<Options>("Options")
        .property("layers", &Options::layers)
        .property("includeTriggers", &Options::includeTriggers);
    registry.service<Service>("Physics")
        .method("raycast", &Service::raycast, {"from", "to", "options"}, "Nearest hit")
        .method("fail", &Service::fail, {"value"}, "Always fails")
        .method("cell", &Service::cell, {"point"}, "Returns two numbers")
        .method("reset", &Service::reset, {}, "Resets")
        .method("twice", [](Service& service, int value) { return service.calls + value * 2; }, {"value"}, "Doubles");
}

}  // namespace

TEST_CASE("methods are called with converted arguments and results") {
    TypeRegistry registry;
    registerAll(registry);
    REQUIRE(registry.finish().ok());
    Service service;
    void* object = TypeInfo::pointer(service);
    const TypeInfo& type = *registry.findByName("Physics");

    SECTION("optional parameters may be left out, and an empty optional is null") {
        CHECK(type.findMethod("raycast")->call(object, {Vec2{1, 1}, Vec2{1, 1}}).value().isNull());
        const Var hit = type.findMethod("raycast")->call(object, {Vec2{1, 1}, Vec2{2, 2}}).value();
        REQUIRE(hit.get<VarStruct>());
        CHECK(*hit.get<VarStruct>()->find("point") == Var(Vec2{1, 1}));
        CHECK(service.calls == 2);
    }
    SECTION("a struct can be passed as named fields") {
        const Var options = VarStruct{{{"includeTriggers", true}, {"layers", VarList{std::string("enemy")}}}};
        const Var hit = type.findMethod("raycast")->call(object, {Vec2{}, Vec2{3, 3}, options}).value();
        CHECK(*hit.get<VarStruct>()->find("distance") == Var(1.0));
    }
    SECTION("an unknown field is an error that names it") {
        const Var options = VarStruct{{{"includeTrigger", true}}};
        const auto result = type.findMethod("raycast")->call(object, {Vec2{}, Vec2{}, options});
        REQUIRE_FALSE(result.ok());
        CHECK(result.error().text() == "argument 3: Options has no field \"includeTrigger\"");
    }
    SECTION("wrong, missing, and extra arguments are errors") {
        CHECK_FALSE(type.findMethod("raycast")->call(object, {Vec2{}, 5}).ok());
        CHECK_FALSE(type.findMethod("raycast")->call(object, {Vec2{}}).ok());
        CHECK_FALSE(type.findMethod("reset")->call(object, {1}).ok());
        CHECK_FALSE(type.findMethod("twice")->call(object, {1.5}).ok());
        CHECK(service.calls == 0);
    }
    SECTION("failures, several results, and function objects work") {
        CHECK(type.findMethod("fail")->call(object, {1}).error().message() == "nothing there");
        CHECK(type.findMethod("cell")->call(object, {Vec2{3, 4}}).value() ==
              Var(VarList{std::int64_t{3}, std::int64_t{4}}));
        CHECK(type.findMethod("cell")->results.size() == 2);
        CHECK(type.findMethod("twice")->call(object, {2.0}).value() == Var(std::int64_t{4}));
    }
}

TEST_CASE("duplicate names and unregistered types are reported") {
    TypeRegistry registry;
    registerAll(registry);
    class Other : public Reflected {
    public:
        void use(NotRegistered) {}
    };
    registry.service<Other>("Physics").method("use", &Other::use, {"value"}, "Uses a type that is not registered");
    const auto result = registry.finish();
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().message().find("Physics is registered twice") != std::string::npos);
    CHECK(result.error().message().find("Physics.use uses a type that is not registered") != std::string::npos);
}

TEST_CASE("an unregistered type inside a list is reported") {
    class Holder : public Reflected {
    public:
        void use(std::vector<NotRegistered>) {}
    };
    TypeRegistry registry;
    registry.service<Holder>("Holder").method("use", &Holder::use, {"values"}, "Takes a list.");
    const auto result = registry.finish();
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().message().find("Holder.use uses a type that is not registered") != std::string::npos);
}

TEST_CASE("properties carry what the editor shows") {
    TypeRegistry registry;
    class Body : public Reflected {
    public:
        float maxGroundAngle = 0;
        std::string layer;
    };
    class Special final : public Body {};
    registry.component<Body>("Body")
        .category("Physics")
        .property("maxGroundAngle", &Body::maxGroundAngle, Attr::step(0.5), Attr::control("angle"))
        .property("layer", &Body::layer, Attr::label("Collides as"), Attr::choices("collisionLayers"), Attr::multiline());
    registry.component<Special>("Special").base<Body>();
    REQUIRE(registry.finish().ok());

    const TypeInfo& type = *registry.findByName("Special");
    CHECK(type.category == "Physics");
    CHECK(type.findProperty("maxGroundAngle")->label == "Max Ground Angle");
    CHECK(type.findProperty("maxGroundAngle")->step == 0.5);
    CHECK(type.findProperty("maxGroundAngle")->control == "angle");
    CHECK(type.findProperty("layer")->label == "Collides as");
    CHECK(type.findProperty("layer")->choices == "collisionLayers");
    CHECK(type.findProperty("layer")->multiline);
}

TEST_CASE("names are split into words, and abbreviations stay together") {
    CHECK(labelFor("speed") == "Speed");
    CHECK(labelFor("flipX") == "Flip X");
    CHECK(labelFor("baseURLPath") == "Base URL Path");
    CHECK(labelFor("") == "");
}

TEST_CASE("mistakes in requirements are found at startup") {
    class A : public Reflected {};
    class B : public Reflected {};
    class C : public Reflected {};
    class Shape : public Reflected {
    public:
        virtual void draw() = 0;
    };
    class Box final : public Shape {
    public:
        void draw() override {}
    };
    TypeRegistry registry;
    const auto messageOf = [&] {
        const auto result = registry.finish();
        return result ? std::string() : std::string(result.error().message());
    };

    SECTION("requirements may be declared in any order") {
        registry.component<A>("A").requires_<B>().requires_<Shape, Box>();
        registry.component<B>("B").requires_<C>();
        registry.component<C>("C");
        registry.component<Shape>("Shape");
        registry.component<Box>("Box").base<Shape>();
        CHECK(messageOf() == "");
    }
    SECTION("a circle") {
        registry.component<A>("A").requires_<B>();
        registry.component<B>("B").requires_<C>();
        registry.component<C>("C").requires_<A>();
        CHECK(messageOf().find("the requirements of A lead back to itself") != std::string::npos);
    }
    SECTION("a type that is not registered") {
        registry.component<A>("A").requires_<B>();
        CHECK(messageOf().find("A requires a component that is not registered") != std::string::npos);
    }
    SECTION("a base type without a variant to add") {
        registry.component<A>("A").requires_<Shape>();
        registry.component<Shape>("Shape");
        CHECK(messageOf().find("A requires Shape, but does not say which kind to add") != std::string::npos);
    }
}
