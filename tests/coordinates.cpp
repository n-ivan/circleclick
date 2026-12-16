#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"
#include "input/Controls.hpp"
#include <cmath>

using namespace practice;

TEST_CASE("Coordinates - every tablet position maps to both screens")
{
    for (int row = 0; row < 240; ++row) {
        for (int column = 0; column < 320; ++column) {
            Point logical = fromTouch(column, row);
            REQUIRE(distanceSquared(screen(logical, true), {column + 40.f, float(row)}) < 0.001f);
            REQUIRE(distanceSquared(screen(logical, false), {float(column), float(row)}) < 0.001f);
        }
    }
}

static void checkBounds(Point target, float radius)
{
    for (bool top : {false, true}) {
        Point pixel = screen(target, top);
        float left = top ? 40 : 0;
        float inset = radius * scale + 3.99f;
        CHECK(pixel.horizontal >= left + inset);
        CHECK(pixel.horizontal <= left + 320 - inset);
        CHECK(pixel.vertical >= inset);
        CHECK(pixel.vertical <= 240 - inset);
    }
}

TEST_CASE("Coordinates - every corner remains hittable on both screens at all circle sizes")
{
    for (int size : {0, 5, 10}) {
        Beatmap map;
        map.size = size;
        map.notes = {{{0, 0}, 1000}, {{512, 0}, 2000}, {{0, 384}, 3000}, {{512, 384}, 4000}};
        map.fitPlayfield();
        Point first = map.notes.front().point;
        CHECK((256 - first.horizontal) / 256 == doctest::Approx((192 - first.vertical) / 192));
        for (Mode mode : {Mode::Tablet, Mode::Touch, Mode::Hybrid}) {
            Controls controls;
            controls.mode = mode;
            Chart chart;
            chart.use(map);
            REQUIRE(chart.rules.hitRadius == Difficulty::from(size, 5, 5).hitRadius);
            for (const auto& note : map.notes) {
                checkBounds(note.point, chart.rules.hitRadius);
                Point pixel = screen(note.point, mode == Mode::Tablet);
                Point aim = fromTouch(std::lround(pixel.horizontal) - (mode == Mode::Tablet ? 40 : 0),
                                      std::lround(pixel.vertical));
                bool hit = controls.hit(mode == Mode::Touch, mode != Mode::Touch);
                CHECK(chart.update(note.time, aim, hit) == Grade::Perfect);
            }
        }
    }
}

TEST_CASE("Coordinates - fit includes stacked notes and the middle of a bending slider")
{
    Beatmap map;
    map.notes = {{{0, 0}, 1000}, {{0, 0}, 1050}, {{100, 170}, 2000, 1, 0, 0, 0},
                 {Spinner::center, 9000, 1, 0, 0, -1, 1000}};
    Slider& slider = map.paths.emplace_back();
    REQUIRE(slider.build({100, 170}, "B|256:700|412:170", 2, 600, .3, 100));
    int duration = slider.duration();
    map.stackCircles(14);
    REQUIRE(map.notes[0].point.horizontal < 0);
    REQUIRE(slider.at(map.notes[2].point, .5f).vertical > 384);
    map.fitPlayfield();
    Chart chart;
    chart.use(map);
    CHECK(map.notes[0].point.horizontal < map.notes[1].point.horizontal);
    CHECK(distanceSquared(map.notes.back().point, Spinner::center) == 0);
    CHECK(slider.duration() == duration);
    for (const auto& note : map.notes)
        checkBounds(note.point, chart.rules.hitRadius);
    for (int i = 0; i <= 100; ++i)
        checkBounds(slider.at(map.notes[2].point, i / 100.f), chart.rules.hitRadius);
}

TEST_CASE("Coordinates - centered charts retain their original positions")
{
    Beatmap map;
    map.notes = {{{64, 64}, 1000}, {{448, 320}, 2000}};
    map.fitPlayfield();
    CHECK(distanceSquared(map.notes.front().point, {64, 64}) == 0);
    CHECK(distanceSquared(map.notes.back().point, {448, 320}) == 0);
}
