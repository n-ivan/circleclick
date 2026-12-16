#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"
#include "spin_point.hpp"
#include <numeric>

using namespace practice;

TEST_CASE("Results - timing buckets count successful hits and exclude misses")
{
    Beatmap map;
    map.notes = {{{100, 100}, 500}, {{100, 100}, 1000}, {{100, 100}, 1500}, {{100, 100}, 2000}};
    Chart chart;
    chart.use(map);
    for (int time : {459, 1000, 1521})
        chart.update(time, {100, 100}, 1);
    chart.update(chart.end, {}, 0);
    CHECK(chart.timedHits == 3);
    CHECK(chart.offsetSum == -20);
    CHECK(chart.timing[8] == 1);
    CHECK(chart.timing[10] == 1);
    CHECK(chart.timing[11] == 1);
    CHECK(std::accumulate(chart.timing.begin(), chart.timing.end(), 0) == 3);
    CHECK(chart.misses() == 1);
}

TEST_CASE("Results - slider heads count once and spinner ends are untimed")
{
    Beatmap map;
    map.notes = {{{0, 0}, 1000, 1, 0, 0, 0}, {Spinner::center, 2000, 1, 0, 0, -1, 2000}};
    REQUIRE(map.paths.emplace_back().build({}, "L|300:0", 1, 250, .5, 100));
    Chart chart;
    chart.use(map);
    chart.update(1025, {}, 1, true);
    chart.update(1200, {100, 0}, 0, true);
    chart.update(1400, {200, 0}, 0, true);
    REQUIRE(chart.update(1500, {250, 0}, 0, true) == Grade::Perfect);
    for (int frame = 0; frame < 125; ++frame)
        chart.update(2000 + 16 * frame, spinPoint(frame / 12.f), 0, true, true);
    REQUIRE(chart.update(4000, spinPoint(125 / 12.f), 0, true, true) == Grade::Perfect);
    CHECK(chart.timedHits == 1);
    CHECK(chart.offsetSum == 25);
    CHECK(chart.timing[11] == 1);
    CHECK(std::accumulate(chart.timing.begin(), chart.timing.end(), 0) == 1);
}
