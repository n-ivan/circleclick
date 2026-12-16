#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"
#include <cmath>

using namespace practice;

TEST_CASE("Circles - hit windows across all difficulty levels")
{
    for (int level = 0; level <= 10; ++level) {
        Beatmap map;
        map.difficulty = map.approach = map.size = level;
        map.notes = {{{200, 100}, 1000}};
        for (int offset = -201; offset <= 201; ++offset) {
            CAPTURE(level);
            CAPTURE(offset);
            Chart chart;
            chart.use(map);
            int error = std::abs(offset);
            Grade expected = error < 80 - 6 * level ? Grade::Perfect :
                             error < 140 - 8 * level ? Grade::Good :
                             error < 200 - 10 * level ? Grade::LateOrEarly :
                             offset < 0 ? Grade::None : Grade::Miss;
            REQUIRE(chart.update(1000 + offset, {200, 100}, 1) == expected);
            if (expected != Grade::None && expected != Grade::Miss)
                REQUIRE(chart.lastOffset == offset);
        }
    }
}

TEST_CASE("Circles - approach rate preempt times")
{
    REQUIRE(Difficulty::from(0, 0, 0).preempt == 1800);
    REQUIRE(Difficulty::from(5, 5, 5).preempt == 1200);
    REQUIRE(Difficulty::from(10, 10, 10).preempt == 450);
}

TEST_CASE("Circles - legacy and modern stacking and overlapping hits")
{
    for (int format : {5, 14}) {
        Beatmap map;
        map.approach = 5;
        map.notes = {{{100, 100}, 1000}, {{300, 300}, 1020}, {{100, 100}, 1050},
                     {{100, 100}, 1100}, {{100, 100}, 2000}};
        map.stackCircles(format);
        REQUIRE((map.notes[0].stack == 2 && map.notes[2].stack == 1 && map.notes[4].stack == 0));
        REQUIRE(std::abs(map.notes[0].point.horizontal - 93.597f) < .01f);
        Chart chart;
        chart.use(map);
        REQUIRE(chart.update(1000, {300, 300}, 1) == Grade::None);
        REQUIRE(chart.update(1000, {126, 100}, 1) == Grade::None);
        REQUIRE(chart.update(1000, {125, 100}, 1) == Grade::None);
        REQUIRE(chart.update(1000, {125, 94}, 1) == Grade::Perfect);
        REQUIRE(chart.update(1020, {300, 300}, 1) == Grade::Perfect);
        REQUIRE(chart.update(1075, {100, 100}, 2) == Grade::Perfect);
        REQUIRE((chart.next == 4 && chart.best == 4));
        REQUIRE((chart.recent[2].offset == 25 && chart.recent[3].offset == -25));
    }
}

TEST_CASE("Circles - a hit and a miss give half accuracy")
{
    Beatmap sample;
    sample.notes = {{{100, 50}, 522}, {{300, 90}, 1593}};
    Chart mapped;
    mapped.use(sample);
    REQUIRE(mapped.update(522, {100, 50}, true) == Grade::Perfect);
    REQUIRE(mapped.update(1744, {}, false) == Grade::Miss);
    REQUIRE((mapped.next == 2 && mapped.accuracy() == 50));
}

TEST_CASE("Circles - No Fail permits recovery at zero health")
{
    Beatmap map;
    for (int index = 0; index < 9; ++index)
        map.notes.push_back({{100, 100}, 500 * index});
    Chart failed;
    failed.use(map);
    failed.update(3500, {}, 0);
    REQUIRE((failed.finished() && failed.failed && failed.next == 7 && failed.health == 0));
    Chart safe;
    safe.use(map);
    safe.noFail = true;
    safe.update(3500, {}, 0);
    REQUIRE((!safe.finished() && !safe.failed && safe.health == 0));
    safe.update(3500, {100, 100}, 1);
    REQUIRE((safe.health == 5 && safe.combo == 1));
}

TEST_CASE("Stacking - legacy repeat path ends and modern repeat tails")
{
    for (int format : {5, 14}) {
        Beatmap map;
        map.notes = {{{100, 100}, 1000, 1, 0, 0, 0}, {{250, 100}, 3030, 2}, {{250, 100}, 3100, 3}};
        REQUIRE(map.paths.emplace_back().build({100, 100}, "L|250:100", 2, 150, .15, 150));
        map.stackCircles(format);
        CHECK(map.notes.front().stack == 0);
        if (format == 5) {
            CHECK(map.notes[1].stack == -1);
            CHECK(map.notes[2].stack == -2);
        } else {
            CHECK(map.notes[1].stack == 1);
            CHECK(map.notes[2].stack == 0);
        }
    }
}
