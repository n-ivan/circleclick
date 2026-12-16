#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"
#include "beatmap/BeatmapParser.hpp"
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
    REQUIRE((slider.duration() == 1000 && slider.events.size() == 6));
    REQUIRE((slider.events[3].elapsed == 600 && slider.events[4].elapsed == 800));
    REQUIRE(slider.at({}, slider.progress(750)).horizontal == 125);
    Chart complete;
    complete.use(map);
    REQUIRE(complete.end == 2500);
    REQUIRE((complete.update(1000, {}, 1, true) == Grade::None && complete.checkpoint));
    for (int offset = 10; offset <= 980; offset += 10)
        complete.update(1000 + offset, slider.at({}, slider.progress(offset)), 0, true);
    REQUIRE(complete.update(2000, {}, 0, false) == Grade::Perfect);
    REQUIRE((complete.best == 7 && complete.accuracy() == 100));
    Chart dropped;
    dropped.use(map);
    dropped.update(1000, {}, 1, true);
    REQUIRE(dropped.update(2000, {}, 0, false) == Grade::LateOrEarly);
    REQUIRE(dropped.combo == 0);
    Chart outside;
    outside.use(map);
    REQUIRE(outside.update(2000, {500, 320}, 0, true) == Grade::Miss);
    Chart recovery;
    recovery.use(map);
    for (auto event : slider.events)
        recovery.update(1000 + event.elapsed, slider.at({}, event.progress), 0, true);
    REQUIRE((recovery.good == 1 && recovery.combo == 6));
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
        REQUIRE((speed.paths[0].duration() == 750 && speed.paths[1].duration() == 1500));
        REQUIRE(speed.paths[0].events.size() == (version < 8 ? 3u : 2u));
        Point tail = speed.paths[0].at(speed.notes[0].point, 1);
        REQUIRE(speed.notes[1].stack == -1);
        CHECK(speed.notes[1].point.horizontal > tail.horizontal);
        CHECK(speed.notes[1].point.vertical > tail.vertical);
    }
    std::remove(fixture);
}
