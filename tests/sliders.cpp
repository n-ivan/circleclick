#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"
#include "beatmap/BeatmapParser.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace practice;

TEST_CASE("Sliders - curve geometry and invalid paths")
{
    Slider arc;
    REQUIRE(arc.build({}, "P|50:50|100:0", 1, 157.08, .2, 100));
    REQUIRE(distanceSquared(arc.at({}, .5f), {50, 50}) < .1f);
    Slider curve;
    REQUIRE(curve.build({}, "B|50:100|100:0|100:0|200:0", 1, 200, .2, 100));
    REQUIRE(curve.at({}, .37f).vertical > 49);
    REQUIRE(std::abs(curve.at({}, 1).vertical) < .1f);
    Slider smooth;
    REQUIRE(smooth.build({}, "C|50:50|100:0", 1, 100, .2, 100));
    REQUIRE(smooth.at({}, .5f).vertical > 30);
    Slider invalid;
    REQUIRE(!invalid.build({}, "L|0:0", 1, 100, .2, 100));
    REQUIRE(!invalid.build({}, "B|bad", 1, 100, .2, 100));
}

TEST_CASE("Sliders - ticks, repeats, release grace and recovery")
{
    Beatmap map;
    map.notes = {{{0, 0}, 1000, 1, 0, 0, 0}};
    Slider& slider = map.paths.emplace_back();
    REQUIRE(slider.build({}, "L|300:0", 2, 250, .5, 100));
    auto aim = [](int elapsed) { return Point{.5f * std::min(elapsed, 1000 - elapsed), 0}; };
    CHECK(slider.at({}, slider.progress(750)).horizontal == doctest::Approx(125));
    for (int release : {0, 950, 980}) {
        CAPTURE(release);
        Chart chart;
        chart.use(map);
        CHECK(chart.end == 2500);
        REQUIRE(chart.update(1000, {}, 1, true) == Grade::None);
        CHECK(chart.combo == 1);
        CHECK(chart.checkpoint);
        for (int elapsed = 10; elapsed <= release; elapsed += 10) {
            int combo = chart.combo;
            REQUIRE(chart.update(1000 + elapsed, aim(elapsed), 0, true) == Grade::None);
            bool tickOrRepeat = elapsed == 200 || elapsed == 400 || elapsed == 500 ||
                                elapsed == 600 || elapsed == 800;
            CHECK(chart.combo == combo + int(tickOrRepeat));
        }
        Grade expected = release == 0 ? Grade::LateOrEarly : release == 950 ? Grade::Good : Grade::Perfect;
        REQUIRE(chart.update(2000, {}, 0, false) == expected);
        CHECK(chart.combo == (release == 980 ? 7 : 0));
        CHECK(chart.best == (release == 0 ? 1 : release == 950 ? 6 : 7));
        if (release == 980)
            CHECK(chart.accuracy() == 100);
    }
    Chart missed;
    missed.use(map);
    REQUIRE(missed.update(2000, {500, 320}, 0, true) == Grade::Miss);

    Chart recovered;
    recovered.use(map);
    for (int elapsed : {200, 400, 500, 600, 800})
        REQUIRE(recovered.update(1000 + elapsed, aim(elapsed), 0, true) == Grade::None);
    CHECK(recovered.update(2000, {}, 0, true) == Grade::Good);
    CHECK(recovered.combo == 6);
}

TEST_CASE("Sliders - speed changes in legacy and modern beatmaps")
{
    const char* fixture = "build/speed-test.osu";
    for (int version : {5, 14}) {
        auto file = std::fopen(fixture, "w");
        REQUIRE(file);
        std::fprintf(file, "osu file format v%d\n[General]\nAudioFilename: song.mp3\n"
                     "[Difficulty]\nSliderMultiplier:1\nSliderTickRate:1\n"
                     "[TimingPoints]\n0,500,4,0,0,100,1\n1000,-50,4,0,0,100,0\n3000,500,4,0,0,100,1\n"
                     "[HitObjects]\n50,50,1000,2,0,L|350:50,1,300\n350,50,1900,1,0\n"
                     "20,100,3000,2,0,L|320:100,1,300\n", version);
        std::fclose(file);
        Beatmap speed;
        REQUIRE(speed.load(fixture, true));
        REQUIRE(speed.paths.size() == 2);
        REQUIRE(speed.notes.size() == 3);
        REQUIRE((speed.paths[0].duration() == 750 && speed.paths[1].duration() == 1500));
        REQUIRE(speed.paths[0].events.size() == (version < 8 ? 3u : 2u));
        Point tail = speed.paths[0].at(speed.notes[0].point, 1);
        REQUIRE(speed.notes[1].stack == -1);
        CHECK(speed.notes[1].point.horizontal > tail.horizontal);
        CHECK(speed.notes[1].point.vertical > tail.vertical);
    }
    std::remove(fixture);
}
