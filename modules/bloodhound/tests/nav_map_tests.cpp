#include "mutt/bloodhound/nav_map.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cmath>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace mutt;
using namespace mutt::bloodhound;
using Catch::Approx;
using Cells = std::vector<Cell>;

namespace {

// # is blocked, a digit is a cost, and . costs 1. The last row is y = 0.
NavMap mapOf(const std::vector<std::string>& rows) {
    const auto height = static_cast<int>(rows.size());
    const auto width = static_cast<int>(rows.front().size());
    const CellArea area{{0, 0}, {width - 1, height - 1}};
    NavMap map(area);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const char c = rows[static_cast<std::size_t>(height - 1 - y)][static_cast<std::size_t>(x)];
            map.setCost({x, y}, c == '#' ? 0.0f : c == '.' ? 1.0f : static_cast<float>(c - '0'));
        }
    }
    map.updateFreeSquares(area);
    return map;
}

// The least cost, by trying every step again and again until nothing gets better.
std::optional<double> leastCost(const NavMap& map, Cell from, Cell to, const SearchOptions& options) {
    const auto fits = [&](Cell cell) {
        for (int y = 0; y < options.size; ++y) {
            for (int x = 0; x < options.size; ++x) {
                if (map.cost({cell.x + x, cell.y + y}) <= 0.0f) {
                    return false;
                }
            }
        }
        return true;
    };
    std::map<Cell, double> costs{{from, 0.0}};
    for (bool isBetter = true; isBetter;) {
        isBetter = false;
        for (const auto& [cell, cost] : std::map(costs)) {
            for (int y = -1; y <= 1; ++y) {
                for (int x = -1; x <= 1; ++x) {
                    const Cell next{cell.x + x, cell.y + y};
                    const bool isDiagonal = x != 0 && y != 0;
                    if ((x == 0 && y == 0) || !fits(next) ||
                        (isDiagonal && (!options.diagonal || !fits({next.x, cell.y}) || !fits({cell.x, next.y})))) {
                        continue;
                    }
                    double step = 0.0;
                    for (int i = 0; i < options.size * options.size; ++i) {
                        step = std::max(step, static_cast<double>(
                                                  map.cost({next.x + i % options.size, next.y + i / options.size})));
                    }
                    const double total = cost + step * (isDiagonal ? std::sqrt(2.0) : 1.0);
                    const auto [known, isNew] = costs.try_emplace(next, total);
                    if (isNew || total < known->second - 1e-9) {
                        known->second = total;
                        isBetter = true;
                    }
                }
            }
        }
    }
    const auto found = costs.find(to);
    return found == costs.end() ? std::nullopt : std::optional(found->second);
}

}  // namespace

TEST_CASE("a path goes around blocked cells and never cuts a corner") {
    const NavMap map = mapOf({"....",  //
                              ".##.",  //
                              ".#..",  //
                              "...."});
    const auto path = map.findPath({0, 1}, {2, 1}, {});
    REQUIRE(path);
    CHECK(path->complete);
    // Past the corner of the wall, it takes two straight steps.
    CHECK(path->cells == Cells{{0, 1}, {0, 0}, {2, 0}, {2, 1}});
    CHECK(path->cost == Approx(4.0));
}

TEST_CASE("steps are only diagonal if that is allowed") {
    const NavMap map = mapOf({"...", "...", "..."});
    CHECK(map.findPath({0, 0}, {2, 2}, {})->cells == Cells{{0, 0}, {2, 2}});
    CHECK(map.findPath({0, 0}, {2, 2}, {})->cost == Approx(2 * std::sqrt(2.0)));
    const auto straight = map.findPath({0, 0}, {2, 2}, {.diagonal = false});
    CHECK(straight->cost == Approx(4.0));
    CHECK(straight->cells.size() >= 3);
}

TEST_CASE("a path prefers cheap cells to a short way") {
    const NavMap map = mapOf({".....",  //
                              ".999.",  //
                              ".999."});
    const auto path = map.findPath({0, 0}, {4, 0}, {.diagonal = false});
    CHECK(path->cells == Cells{{0, 0}, {0, 2}, {4, 2}, {4, 0}});
    CHECK(path->cost == Approx(8.0));
}

TEST_CASE("a target that cannot be reached gives no path, or one to the nearest cell") {
    const NavMap map = mapOf({"...#.",  //
                              "...#.",  //
                              "...#."});
    CHECK_FALSE(map.findPath({0, 0}, {4, 2}, {}));
    CHECK_FALSE(map.findPath({0, 0}, {3, 2}, {}));  // blocked
    CHECK_FALSE(map.findPath({3, 0}, {0, 0}, {}));
    const auto near = map.findPath({0, 0}, {4, 2}, {.nearest = true});
    REQUIRE(near);
    CHECK_FALSE(near->complete);
    CHECK(near->cells.back() == Cell{2, 2});
    // The same for one outside of the map.
    CHECK(map.findPath({0, 0}, {-5, 1}, {.nearest = true})->cells.back() == Cell{0, 1});
}

TEST_CASE("a search gives up beyond the highest cost") {
    const NavMap map = mapOf({"......"});
    CHECK(map.findPath({0, 0}, {5, 0}, {.maxCost = 5.0f}));
    CHECK_FALSE(map.findPath({0, 0}, {5, 0}, {.maxCost = 4.5f}));
    const auto near = map.findPath({0, 0}, {5, 0}, {.nearest = true, .maxCost = 3.0f});
    REQUIRE(near);
    CHECK(near->cells.back() == Cell{3, 0});
}

TEST_CASE("large units take the wide way around a narrow gap") {
    const NavMap map = mapOf({".........",  //
                              ".........",  //
                              ".........",  //
                              "...###...",  //
                              "...###...",  //
                              ".........",  //
                              "...###...",  //
                              "...###..."});
    const Cell from{0, 2};
    const Cell to{6, 2};
    CHECK(map.findPath(from, to, {})->cells == Cells{from, to});
    const int size = GENERATE(2, 3);
    CAPTURE(size);
    const auto path = map.findPath(from, to, {.size = size});
    REQUIRE(path);
    for (std::size_t i = 1; i < path->cells.size(); ++i) {
        CHECK(map.isClear(path->cells[i - 1], path->cells[i], size));
    }
    CHECK(path->cost > 7.0);
    CHECK_FALSE(map.isClear(from, to, size));
    CHECK_FALSE(map.fits(from, 4));
}

TEST_CASE("paths in random maps cost as little as any") {
    std::mt19937 random(static_cast<std::uint32_t>(GENERATE(range(1, 41))));
    const auto upTo = [&](int most) { return static_cast<int>(random() % static_cast<unsigned>(most + 1)); };
    std::vector<std::string> rows(9, std::string(11, '.'));
    for (std::string& row : rows) {
        for (char& cell : row) {
            const int kind = upTo(9);
            cell = kind < 3 ? '#' : kind < 6 ? static_cast<char>('1' + upTo(8)) : '.';
        }
    }
    const NavMap map = mapOf(rows);
    const SearchOptions options{.size = 1 + upTo(1), .diagonal = upTo(1) == 1};
    std::vector<Cell> free;
    for (int i = 0; i < 99; ++i) {
        if (map.fits({i % 11, i / 11}, options.size)) {
            free.push_back({i % 11, i / 11});
        }
    }
    REQUIRE(free.size() > 2);
    for (int i = 0; i < 10; ++i) {
        const Cell from = free[static_cast<std::size_t>(upTo(static_cast<int>(free.size()) - 1))];
        const Cell to = free[static_cast<std::size_t>(upTo(static_cast<int>(free.size()) - 1))];
        const auto path = map.findPath(from, to, options);
        const auto least = leastCost(map, from, to, options);
        REQUIRE(path.has_value() == least.has_value());
        if (path) {
            CHECK(path->cost == Approx(*least));
            CHECK(path->cells.front() == from);
            CHECK(path->cells.back() == to);
            for (std::size_t j = 1; j < path->cells.size(); ++j) {
                CHECK(map.isClear(path->cells[j - 1], path->cells[j], options.size));
            }
            CHECK(map.findPath(from, to, options)->cells == path->cells);
        }
    }
}

TEST_CASE("the largest free squares are the same after a change as after a new start") {
    std::mt19937 random(5);
    const CellArea area{{-3, 2}, {26, 21}};
    NavMap map(area);
    for (int step = 0; step < 60; ++step) {
        const Cell low{-3 + static_cast<int>(random() % 30), 2 + static_cast<int>(random() % 20)};
        const Cell high{std::min(26, low.x + static_cast<int>(random() % 9)), std::min(21, low.y + static_cast<int>(random() % 9))};
        const float cost = random() % 3 == 0 ? 0.0f : 1.0f;
        for (int y = low.y; y <= high.y; ++y) {
            for (int x = low.x; x <= high.x; ++x) {
                map.setCost({x, y}, cost);
            }
        }
        map.updateFreeSquares({low, high});
    }
    NavMap fresh = map;
    fresh.updateFreeSquares(area);
    for (int y = 2; y <= 21; ++y) {
        for (int x = -3; x <= 26; ++x) {
            for (int size = 1; size < 12; ++size) {
                REQUIRE(map.fits({x, y}, size) == fresh.fits({x, y}, size));
            }
        }
    }
}

TEST_CASE("the free cell nearest to a blocked place is at most two cells away") {
    const NavMap map = mapOf({"#####.", "######", "######", ".#####"});
    CHECK(map.freeCellNear({0.5f, 0.5f}, 1) == Cell{0, 0});
    CHECK(map.freeCellNear({1.2f, 1.2f}, 1) == Cell{0, 0});
    CHECK(map.freeCellNear({3.5f, 3.5f}, 1) == Cell{5, 3});
    CHECK_FALSE(map.freeCellNear({3.5f, 0.5f}, 1));
    CHECK_FALSE(map.freeCellNear({1e30f, -1e30f}, 1));
    CHECK_FALSE(NavMap().freeCellNear({0, 0}, 1));
}
