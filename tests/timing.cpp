#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"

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
    CHECK(chart.misses() == 1);
}

TEST_CASE("Results - slider heads count once and spinner ends are untimed")
{
    Beatmap map;
    map.notes = {{{0, 0}, 1000, 1, 0, 0, 0}, {Spinner::center, 2000, 1, 0, 0, -1, 1000}};
    REQUIRE(map.paths.emplace_back().build({}, "L|300:0", 1, 250, .5, 100));
    Chart chart;
    chart.use(map);
    chart.update(1025, {}, 1, true);
    chart.update(1500, {250, 0}, 0, true);
    chart.update(chart.end, {}, 0);
    CHECK(chart.timedHits == 1);
    CHECK(chart.offsetSum == 25);
}
