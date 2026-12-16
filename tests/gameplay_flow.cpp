#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"
#include <cstdio>

using namespace practice;

TEST_CASE("Gameplay - intro skip leaves time for the first countdown")
{
    const char* path = "build/gameplay-flow.osu";
    auto file = std::fopen(path, "w");
    REQUIRE(file);
    std::fputs("osu file format v4\n[General]\nAudioFilename: song.ogg\nCountdown:2\nCountdownOffset:1\n"
               "[Events]\n2,12000,16000\nBreak,15000,18000\n2,40000,39000\n"
               "[TimingPoints]\n0,500,4,1,0,100,1\n9500,-50,4,1,0,100,0\n"
               "[HitObjects]\n100,100,10000,1,0\n400,100,20000,1,0\n", file);
    std::fclose(file);
    Beatmap map;
    const bool loaded = map.load(path, true);
    std::remove(path);
    REQUIRE(loaded);
    REQUIRE(map.breaks.size() == 1);
    CHECK(map.breaks.front().start == 12024);
    CHECK(map.breaks.front().end == 18024);

    Chart chart;
    chart.use(map);
    CHECK(chart.skipTarget() == 5774);
    chart.update(chart.skipTarget(), {}, 0);
    CHECK(chart.skipTarget() == 0);
    CHECK(chart.health == 100);
    CHECK(chart.countdown() == 0);
    chart.update(6024, {}, 0);
    CHECK(chart.countdown() == 3);
    chart.update(7024, {}, 0);
    CHECK(chart.countdown() == 2);
    chart.update(8024, {}, 0);
    CHECK(chart.countdown() == 1);
    chart.update(9024, {}, 0);
    CHECK(chart.countdown() == 0);
    CHECK(chart.update(10024, {100, 100}, 1) == Grade::Perfect);

    map.countdown = 0;
    chart.use(map);
    CHECK(chart.skipTarget() == 8574);
    chart.update(9900, {}, 0);
    CHECK(chart.countdown() == 0);

    map.countdown = 3;
    map.countdownOffset = 0;
    chart.use(map);
    chart.update(9274, {}, 0);
    CHECK(chart.countdown() == 3);
    chart.update(9524, {}, 0);
    CHECK(chart.countdown() == 2);
}

TEST_CASE("Gameplay - declared breaks preserve health and combo after slider tails")
{
    Beatmap map;
    map.notes = {{{100, 100}, 1000, 1, 0, 0, 0}, {{400, 100}, 6000, 2}};
    REQUIRE(map.paths.emplace_back().build({100, 100}, "L|200:100", 1, 100, .1, 100));
    map.breaks = {{1500, 5000}};
    Chart chart;
    chart.use(map);
    chart.update(1000, {100, 100}, 1, true, true);
    chart.update(1750, {175, 100}, 0, true, true);
    CHECK_FALSE(chart.currentBreak());
    CHECK(chart.update(2000, {200, 100}, 0, true, true) == Grade::Perfect);
    REQUIRE(chart.currentBreak());
    CHECK(chart.currentBreak()->start == 2000);
    float health = chart.health;
    chart.update(4999, {}, 0);
    CHECK(chart.health == health);
    CHECK(chart.combo == 2);
    chart.update(5000, {}, 0);
    CHECK_FALSE(chart.currentBreak());
    chart.update(5700, {}, 0);
    CHECK(chart.health < health);
    CHECK(chart.update(6000, {400, 100}, 1) == Grade::Perfect);
    CHECK(chart.best == 3);
    chart.update(6500, {}, 0);
    CHECK(chart.health == 100);
}

TEST_CASE("Gameplay - drain depends on HP and elapsed chart time")
{
    Beatmap low, high;
    low.notes = high.notes = {{{100, 100}, 1000}, {{200, 100}, 51000}};
    low.drain = 0;
    high.drain = 10;
    Chart easy, hard, stepped;
    easy.use(low);
    hard.use(high);
    stepped.use(high);
    for (Chart* chart : {&easy, &hard, &stepped}) {
        chart->update(900, {}, 0);
        CHECK(chart->health == 100);
        chart->update(1000, {100, 100}, 1);
    }
    easy.update(4000, {}, 0);
    hard.update(4000, {}, 0);
    for (int time = 1016; time < 4000; time += 16)
        stepped.update(time, {}, 0);
    stepped.update(4000, {}, 0);
    CHECK(easy.health == doctest::Approx(97));
    CHECK(hard.health == doctest::Approx(88));
    CHECK(stepped.health == doctest::Approx(hard.health));
    hard.update(51000, {200, 100}, 1);
    CHECK(hard.failed);
    CHECK(hard.next == 1);
    CHECK(hard.time == 26000);
    stepped.noFail = true;
    CHECK(stepped.update(51000, {200, 100}, 1) == Grade::Perfect);
    CHECK(stepped.health == 5);
}

TEST_CASE("Gameplay - follow points use the stacked slider tail and stop at breaks and combos")
{
    for (int format : {5, 14}) {
        Beatmap map;
        map.notes = {{{100, 100}, 1000, 1, 0, 0, 0}, {{400, 100}, 3100, 2}, {{100, 100}, 3500}};
        REQUIRE(map.paths.emplace_back().build({100, 100}, "L|250:100", 2, 150, .15, 600));
        map.stackCircles(format);
        Chart chart;
        chart.use(map);
        auto dots = chart.followPoints(1);
        REQUIRE(dots.count > 0);
        CHECK(distanceSquared(dots.from, chart.target(0)) == 0);
        CHECK(distanceSquared(dots.to, chart.target(1)) == 0);
        CHECK(dots.start == 3000);
        CHECK(chart.followPoints(2).count == 0);
    }

    Beatmap map;
    map.notes = {{{100, 100}, 1000}, {{400, 100}, 4000, 2},
                 {Spinner::center, 5000, 1, 0, 0, -1, 1000}, {{400, 100}, 7500, 2}};
    map.breaks = {{1400, 3500}};
    Chart chart;
    chart.use(map);
    CHECK(chart.followPoints(1).count == 0);
    CHECK(chart.followPoints(2).count == 0);
    CHECK(chart.followPoints(3).count == 0);
}
