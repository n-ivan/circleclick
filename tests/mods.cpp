#include <doctest/doctest.h>
#include "audio/Playback.hpp"
#include "gameplay/Chart.hpp"

using namespace practice;

TEST_CASE("Mods - conflicting choices replace each other while other mods compose")
{
    unsigned mods = Mod::NoFail | Mod::Easy | Mod::DoubleTime | Mod::Hidden;
    REQUIRE(validMods(mods));
    mods = toggleMod(mods, Mod::HardRock);
    mods = toggleMod(mods, Mod::HalfTime);
    CHECK(validMods(mods));
    CHECK(modLabel(mods) == "NF+HR+HD+HT");
    CHECK(modRate(mods) == .75);
    CHECK(modLabel(toggleMod(mods, Mod::Hidden)) == "NF+HR+HT");
    CHECK(modLabel(0).empty());
    CHECK_FALSE(validMods(Mod::Easy | Mod::HardRock));
    CHECK_FALSE(validMods(Mod::DoubleTime | Mod::HalfTime));
    CHECK_FALSE(validMods(256));
}

TEST_CASE("Mods - ranked points multiply across mods without changing accuracy")
{
    Beatmap map;
    map.notes = {{{140, 130}, 1000}, {{300, 240}, 1500}};
    Chart chart;
    chart.use(map, Mod::NoFail | Mod::Hidden | Mod::DoubleTime | Mod::Flashlight);
    REQUIRE(chart.noFail);
    REQUIRE(chart.update(1000, chart.target(0), 1) == Grade::Perfect);
    REQUIRE(chart.update(1500 + chart.rules.great + 1, chart.target(1), 1) == Grade::Good);
    CHECK(chart.baseScore() == 400);
    CHECK(chart.score() == 266);
    chart.bonus = 1000;
    CHECK(chart.score() == 931);
    CHECK(chart.accuracy() == doctest::Approx(200.0 / 3));

    chart.use(map, Mod::NoFail);
    chart.health = 1;
    chart.update(chart.end, {}, 0);
    CHECK_FALSE(chart.failed);
    CHECK(chart.health == 0);
    CHECK(chart.misses() == 2);
    chart.use(map);
    CHECK_FALSE(chart.noFail);
    CHECK(chart.activeMods == 0);
    CHECK(chart.score() == 0);
}

TEST_CASE("Mods - Easy changes difficulty and keeps enlarged objects reachable")
{
    Beatmap map;
    map.approach = 6;
    map.notes = {{{200, 44}, 1000}, {{300, 270}, 8000}};
    Chart original, easy;
    original.use(map);
    easy.use(map, Mod::Easy | Mod::HalfTime);
    CHECK(easy.rules.hitRadius > original.rules.hitRadius);
    CHECK(easy.rules.preempt > original.rules.preempt);
    CHECK(easy.rules.great > original.rules.great);
    CHECK(easy.target(0).vertical > easy.rules.hitRadius);
    CHECK(easy.target(0).vertical > original.target(0).vertical);
    CHECK(map.notes[0].point.vertical == 44);
    for (auto* chart : {&original, &easy}) {
        chart->update(1000, chart->target(0), 1);
        chart->update(6000, {}, 0);
    }
    CHECK(easy.health > original.health);
    CHECK(easy.score() == 45);
}

TEST_CASE("Mods - Hard Rock mirrors slider geometry, hits and follow points on retries")
{
    Beatmap map;
    map.approach = 8;
    map.difficulty = 8;
    map.notes = {{{100, 80}, 1000, 1, 0, 0, 0}, {{350, 260}, 2600, 2}};
    REQUIRE(map.paths.emplace_back().build({100, 80}, "L|100:200", 1, 120, .12, 40));
    Chart chart;
    chart.use(map, Mod::HardRock | Mod::DoubleTime);
    CHECK(chart.rules.preempt == Difficulty::from(6.5f, 10, 10).preempt);
    CHECK(chart.rules.great == Difficulty::from(6.5f, 10, 10).great);
    CHECK(chart.rules.hitRadius == doctest::Approx(Difficulty::from(6.5f, 10, 10).hitRadius));
    CHECK(chart.target(0).vertical == 304);
    CHECK(chart.slider(0)->at(chart.target(0), 1).vertical == 184);
    CHECK(chart.followPoints(1).from.vertical == 184);
    CHECK(chart.followPoints(1).to.vertical == 124);
    CHECK(chart.noteTime(0) == 1000);
    CHECK(chart.slider(0)->duration() == 1000);

    chart.update(1000, map.notes[0].point, 1, true, true);
    CHECK_FALSE(chart.headJudged(0));
    chart.update(1000, chart.target(0), 1, true, true);
    const auto* slide = chart.activeObject(0);
    REQUIRE(slide);
    CHECK(slide->collected == 1);
    for (int now = 1020; now < 2000; now += 20)
        chart.update(now, chart.slider(0)->at(chart.target(0), chart.slider(0)->progress(now - 1000)), 0, true, true);
    CHECK(chart.update(2000, {100, 184}, 0, true, true) == Grade::Perfect);

    chart.use(map, Mod::HardRock);
    CHECK(chart.target(0).vertical == 304);
    CHECK(chart.slider(0)->at(chart.target(0), 1).vertical == 184);
    chart.use(map);
    CHECK(chart.target(0).vertical == 80);
    CHECK(chart.slider(0)->at(chart.target(0), 1).vertical == 200);
}

TEST_CASE("Mods - source samples drive judgments and the calibration stays in real milliseconds")
{
    Beatmap map;
    map.notes = {{{150, 150}, 6000}};
    for (const auto mod : {Mod::DoubleTime, Mod::HalfTime}) {
        CAPTURE(mod);
        Chart chart;
        chart.use(map, mod);
        PlaybackClock clock;
        clock.rate = 48000;
        clock.speed = modRate(mod);
        int offset = clock.songDuration(40);
        int seek = chart.skipTarget() + offset;
        REQUIRE(seek > 0);
        clock.origin = clock.completed = seek * 48;
        clock.update(0, true, false);
        CHECK(adjustedTime(clock.elapsed, offset, chart.end) == chart.skipTarget());
        CHECK(clock.played() == 0);

        int timestamp = 6000 + offset + clock.songDuration(20);
        clock.completed = timestamp * 48;
        clock.update(0, true, false);
        CHECK(chart.update(adjustedTime(clock.elapsed, offset, chart.end), chart.target(0), 1) == Grade::Perfect);
        CHECK(chart.lastOffset == 20);
    }
}

TEST_CASE("Mods - Autoplay hits circles, follows repeats and spins across slow frames")
{
    Beatmap map;
    map.notes = {{{100, 80}, 1000, 1, 0, 0, 0}, {{350, 260}, 1450},
                 {Spinner::center, 2400, 1, 0, 0, -1, 1700}, {{300, 260}, 2600},
                 {{220, 160}, 2600}, {Spinner::center, 4200, 1, 0, 0, -1, 125}};
    REQUIRE(map.paths.emplace_back().build({100, 80}, "L|100:200", 2, 120, .2, 40));
    auto mods = Mod::Autoplay | Mod::HardRock | Mod::DoubleTime;
    Chart smooth, sparse;
    smooth.use(map, mods);
    sparse.use(map, mods);

    smooth.update(1200, {}, 0);
    auto slider = smooth.activeObject(0);
    REQUIRE(slider);
    CHECK(slider->following);
    CHECK(smooth.autoplayCursor().vertical == doctest::Approx(264));
    smooth.update(2430, {}, 0);
    CHECK(distanceSquared(smooth.autoplayCursor(), Spinner::center) == doctest::Approx(64 * 64));
    smooth.update(2770, {}, 0);
    smooth.interruptInput();
    for (int now = 2770; now < smooth.end; now += 11)
        smooth.update(now, {}, 0);
    smooth.update(smooth.end, {}, 0);
    sparse.update(sparse.end, {5, 5}, 2, true, true);

    CHECK(smooth.perfect == smooth.count);
    CHECK(smooth.best == smooth.count + int(map.paths[0].events.size()));
    CHECK(smooth.bonus > 0);
    CHECK(smooth.timedHits == 4);
    CHECK(smooth.offsetSum == 0);
    CHECK(smooth.accuracy() == 100);
    CHECK(smooth.score() == 0);
    CHECK(sparse.perfect == smooth.perfect);
    CHECK(sparse.best == smooth.best);
    CHECK(sparse.bonus == smooth.bonus);
    CHECK_FALSE(sparse.failed);

    sparse.use(map);
    sparse.update(sparse.end, {}, 0);
    CHECK(sparse.perfect == 0);
    CHECK(sparse.misses() == sparse.count);
}
