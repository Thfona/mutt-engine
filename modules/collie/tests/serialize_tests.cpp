#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "mutt/beagle/log.h"
#include "mutt/collie/serialize.h"

using namespace mutt;
using namespace mutt::collie;

namespace {

enum class Shape { Round, Square };
struct Point {
    int x = 0;
    int y = 7;
};

class Base : public Reflected {
public:
    float mass() const { return mass_; }
    void setMass(float value) { mass_ = value; }

private:
    float mass_ = 1;
};

// A second base class makes sure that pointers to Reflected and to the class can differ.
struct Extra {
    virtual ~Extra() = default;
    int padding = 3;
};

class Widget : public Extra, public Base {
public:
    bool flag = false;
    std::int32_t count = 3;
    std::int64_t big = 0;
    double precise = 0;
    std::string text;
    Vec2 position;
    Rect area;
    Color tint;
    Shape shape = Shape::Round;
    Point point;
    std::vector<Point> points;
    std::vector<float> numbers;
    std::optional<bool> loop;
    int hidden = 5;
    std::shared_ptr<const Value> raw;

    Result<void> setText(std::string value) {
        if (value == "bad") {
            return Error(ErrorCode::InvalidArgument, "bad text");
        }
        text = std::move(value);
        return {};
    }
};

struct Fixture {
    TypeRegistry registry;
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    const TypeInfo* type = nullptr;

    Fixture() {
        beagle::logger().addSink(log);
        registry.enum_<Shape>("Shape").value("round", Shape::Round).value("square", Shape::Square);
        registry.struct_<Point>("Point").property("x", &Point::x).property("y", &Point::y);
        registry.component<Base>("Base").property("mass", &Base::mass, &Base::setMass, Attr::min(0.5), Attr::max(10));
        registry.component<Widget>("Widget")
            .property("flag", &Widget::flag)
            .property("count", &Widget::count, Attr::renamedFrom("amount"))
            .property("big", &Widget::big)
            .property("precise", &Widget::precise)
            .property("text", &Widget::text, &Widget::setText)
            .property("position", &Widget::position)
            .property("area", &Widget::area)
            .property("tint", &Widget::tint)
            .property("shape", &Widget::shape)
            .property("point", &Widget::point)
            .property("points", &Widget::points)
            .property("numbers", &Widget::numbers)
            .property("loop", &Widget::loop)
            .property("hidden", &Widget::hidden, Attr::transient())
            .property("raw", &Widget::raw)
            .property("double", [](const Widget& w) { return w.count * 2; })
            .base<Base>();
        REQUIRE(registry.finish().ok());
        type = registry.find<Widget>();
    }
    ~Fixture() { beagle::logger().removeSink(log.get()); }

    std::string save(const Widget& widget) const {
        return write(writeProperties(*type, TypeInfo::pointer(widget), nullptr).value()).value();
    }
    Result<void> load(Widget& widget, std::string_view text, Object* unknown = nullptr) const {
        const Value value = parse(text).value();
        return readProperties(*type, TypeInfo::pointer(widget), *value.asObject(), nullptr, "Widget", unknown);
    }
};

}  // namespace

TEST_CASE_METHOD(Fixture, "properties equal to their default are not written") {
    CHECK(save(Widget()) == "{}\n");
}

TEST_CASE_METHOD(Fixture, "every property type survives a round trip with identical text") {
    Widget widget;
    widget.setMass(2.5f);
    widget.flag = true;
    widget.count = -4;
    widget.big = 1'234'567'890'123;
    widget.precise = 0.1;
    widget.text = "hello";
    widget.position = {0.1f, -2};
    widget.area = {1, 2, 3, 4};
    widget.tint = {1, 0, 0, 1};
    widget.shape = Shape::Square;
    widget.point = {1, 7};
    widget.points = {{1, 2}, {0, 7}};
    widget.numbers = {1, 0.3f};
    widget.loop = false;
    widget.raw = std::make_shared<const Value>(parse(R"({"0,0": [1, -1]})").value());

    const std::string text = save(widget);
    Widget loaded;
    REQUIRE(load(loaded, text).ok());
    CHECK(save(loaded) == text);
    CHECK(loaded.mass() == 2.5f);
    CHECK(loaded.position == widget.position);
    CHECK(loaded.shape == Shape::Square);
    CHECK(loaded.points.size() == 2);
    CHECK(loaded.points[1].y == 7);
    CHECK(loaded.loop == false);
    CHECK(log->warningCount() == 0);
    // Base properties come first, in registration order.
    CHECK(text.starts_with("{\n  \"mass\": 2.5,\n  \"flag\": true,"));
}

TEST_CASE_METHOD(Fixture, "out-of-range values are clamped on load with a warning") {
    Widget widget;
    REQUIRE(load(widget, R"({"mass": -3})").ok());
    CHECK(widget.mass() == 0.5f);
    CHECK(log->warningCount() == 1);
    REQUIRE(load(widget, R"({"mass": 99})").ok());
    CHECK(widget.mass() == 10.0f);
}

TEST_CASE_METHOD(Fixture, "an old property name is still accepted") {
    Widget widget;
    REQUIRE(load(widget, R"({"amount": 9})").ok());
    CHECK(widget.count == 9);
}

TEST_CASE_METHOD(Fixture, "unknown properties are kept and reported") {
    Widget widget;
    Object unknown;
    REQUIRE(load(widget, R"({"future": [1, 2], "count": 1})", &unknown).ok());
    CHECK(widget.count == 1);
    CHECK(unknown.contains("future"));
    CHECK(log->contains("unknown property \"future\""));
}

TEST_CASE_METHOD(Fixture, "values of the wrong type are errors that name the property") {
    Widget widget;
    for (const char* text : {R"({"flag": 1})", R"({"count": 1.5})", R"({"count": 99999999999})", R"({"position": [1]})",
                             R"({"tint": "red"})", R"({"shape": "oval"})", R"({"point": {"z": 1}})",
                             R"({"numbers": [1, "a"]})", R"({"text": "bad"})", R"({"flag": null})"}) {
        CAPTURE(text);
        const auto result = load(widget, text);
        REQUIRE_FALSE(result.ok());
        CHECK(result.error().text().starts_with("Widget: "));
    }
}

TEST_CASE_METHOD(Fixture, "a number that is not finite cannot be saved") {
    Widget widget;
    widget.precise = std::nan("");
    const auto result = writeProperties(*type, TypeInfo::pointer(widget), nullptr);
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().text().starts_with("Widget.precise: "));
}

TEST_CASE("references have the documented form") {
    const auto id = Id64::parse("9f2c41d07ab3e815").value();
    const auto component = Id64::parse("03bd6612f08a7c94").value();
    const FileReference one = readReference(writeReference({{id}, component})).value();
    CHECK(one.path == std::vector{id});
    CHECK(one.component == component);
    CHECK(*writeReference({{id}, {}}).asObject()->find("$object")->asString() == "9f2c41d07ab3e815");
    CHECK(readReference(writeReference({{id, component}, {}})).value().path.size() == 2);
    CHECK_FALSE(readReference(parse(R"({"$object": "xyz"})").value()).ok());

    CHECK(readAssetReference(parse(R"({"path": "res://a.png"})").value()).value().path == "res://a.png");
    CHECK_FALSE(readAssetReference(parse("{}").value()).ok());
}
