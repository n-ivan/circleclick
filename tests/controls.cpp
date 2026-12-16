#include <doctest/doctest.h>
#include "input/Controls.hpp"
#include "gameplay/Chart.hpp"
#include <cstdio>

using namespace practice;

TEST_CASE("Circle Pad - centre drift and threshold jitter do not repeat a held hit")
{
    PadHit pad;
    CHECK_FALSE(pad.update(0, 0, true));
    CHECK_FALSE(pad.update(30, 25, true));
    CHECK_FALSE(pad.update(0, 58, true));
    CHECK(pad.update(45, 45, true));
    CHECK_FALSE(pad.update(0, 58, true));
    CHECK(pad.held());
    CHECK_FALSE(pad.update(0, 130, true));
    CHECK_FALSE(pad.update(130, 0, true));
    CHECK_FALSE(pad.update(0, -130, true));
    CHECK(pad.held());
    CHECK_FALSE(pad.update(0, 52, true));
    CHECK_FALSE(pad.held());
    CHECK(pad.update(0, -95, true));
}

TEST_CASE("Circle Pad - repeated outward flicks hit a stream without releasing the hold")
{
    PadHit pad;
    pad.update(0, 0, true);
    CHECK(pad.update(80, 0, true));
    for (int stroke = 0; stroke < 3; ++stroke) {
        for (int x : {135, 120, 104, 89, 94, 103}) {
            CHECK_FALSE(pad.update(x, 0, true));
            CHECK(pad.held());
        }
        CHECK(pad.update(119, 0, true));
        CHECK(pad.held());
    }
}

TEST_CASE("Circle Pad - a shallow bounce does not retrigger and a reversal resets the pullback")
{
    PadHit pad;
    pad.update(0, 0, true);
    REQUIRE(pad.update(90, 90, true));
    CHECK_FALSE(pad.update(77, 77, true));
    CHECK_FALSE(pad.update(99, 99, true));
    CHECK_FALSE(pad.update(60, 60, true));
    CHECK(pad.update(-85, -85, true));
    CHECK_FALSE(pad.update(-99, -99, true));
    CHECK(pad.held());
}

TEST_CASE("Circle Pad - rapid reversals can hit consecutive notes without a sampled centre")
{
    PadHit pad;
    Beatmap map;
    Point aim = fromTouch(80, 100);
    map.notes = {{aim, 1000}, {aim, 1060}, {aim, 1120}};
    Chart chart;
    chart.use(map);
    pad.update(0, 0, true);
    for (int time : {1000, 1060, 1120}) {
        int x = time == 1060 ? -110 : 120;
        bool press = pad.update(x, 10, true);
        CHECK(chart.update(time, aim, press, pad.held(), true) == Grade::Perfect);
    }
    CHECK_FALSE(pad.update(-100, 120, true));
    CHECK(pad.held());
}

TEST_CASE("Circle Pad - a menu tilt cannot trigger a hit until released")
{
    PadHit pad;
    pad.update(0, 0, true);
    CHECK_FALSE(pad.update(100, 0, false));
    CHECK_FALSE(pad.update(110, 0, true));
    CHECK_FALSE(pad.held());
    pad.update(0, 0, true);
    CHECK(pad.update(110, 0, true));
    CHECK_FALSE(pad.update(110, 0, false));
    CHECK_FALSE(pad.held());
}

TEST_CASE("Controls - mode cycling and touch versus button hits")
{
    Controls controls;
    REQUIRE(controls.mode == Mode::Tablet);
    REQUIRE((!controls.hit(true, false) && controls.hit(false, true)));
    controls.cycle(true);
    REQUIRE(controls.mode == Mode::Touch);
    Beatmap taps;
    taps.notes = {{fromTouch(80, 100), 1000}};
    Chart tapping;
    tapping.use(taps);
    REQUIRE(tapping.update(950, {}, controls.hit(true, false)) == Grade::None);
    REQUIRE(tapping.update(970, fromTouch(80, 100), controls.hit(false, false)) == Grade::None);
    REQUIRE(tapping.update(990, fromTouch(80, 100), controls.hit(false, true)) == Grade::None);
    REQUIRE(tapping.update(1000, fromTouch(80, 100), controls.hit(true, true)) == Grade::Perfect);
    controls.cycle(true);
    REQUIRE(controls.mode == Mode::Hybrid);
    REQUIRE((!controls.hit(true, false) && controls.hit(false, true)));
    controls.cycle(true);
    REQUIRE(controls.mode == Mode::Tablet);
    controls.cycle(false);
    REQUIRE(controls.mode == Mode::Hybrid);
}

TEST_CASE("Controls - settings round trip, legacy files and conflicting bindings")
{
    Controls controls;
    controls.mode = Mode::Hybrid;
    controls.buttons[0] = 4;
    controls.offset = -85;
    controls.noFail = true;
    controls.menuMusicPaused = true;
    controls.performance = true;
    controls.backgroundDim = 40;
    controls.musicVolume = 35;
    controls.hitVolume = 0;
    controls.cacheMiB = 32;
    controls.uiVolume = 55;
    controls.buttons[1] = Controls::circlePad;
    const char* path = "build/test-controls.cfg";
    REQUIRE(controls.save(path));
    Controls restored;
    REQUIRE(restored.load(path));
    CHECK(restored.buttons[1] == Controls::circlePad);
    REQUIRE((restored.offset == -85 && restored.noFail && restored.menuMusicPaused));
    CHECK(restored.performance);
    CHECK(restored.backgroundDim == 40);
    CHECK(restored.musicVolume == 35);
    CHECK(restored.hitVolume == 0);
    CHECK(restored.cacheMiB == 32);
    CHECK(restored.uiVolume == 55);
    auto storageOnly = std::fopen(path, "w");
    REQUIRE(storageOnly);
    std::fputs("v1 2 4 8 -85 1 1 1 40 35 0 128\n", storageOnly);
    std::fclose(storageOnly);
    REQUIRE(restored.load(path));
    CHECK(restored.cacheMiB == 128);
    CHECK(restored.uiVolume == 100);
    auto malformedVolume = std::fopen(path, "w");
    REQUIRE(malformedVolume);
    std::fputs("v1 2 4 8 -85 1 1 1 40 35 0 32 125\n", malformedVolume);
    std::fclose(malformedVolume);
    REQUIRE(restored.load(path));
    CHECK(restored.cacheMiB == 32);
    CHECK(restored.uiVolume == 100);
    auto previous = std::fopen(path, "w");
    REQUIRE(previous);
    std::fputs("v1 2 4 8 -85 1\n", previous);
    std::fclose(previous);
    REQUIRE((restored.load(path) && !restored.menuMusicPaused && restored.noFail));
    CHECK(restored.musicVolume == 100);
    CHECK(restored.hitVolume == 100);
    CHECK(restored.cacheMiB == 64);
    CHECK(restored.uiVolume == 100);
    CHECK_FALSE(restored.performance);
    CHECK(restored.backgroundDim == Controls::defaultDim);
    REQUIRE((restored.mode == Mode::Hybrid && restored.buttons[0] == 4 && restored.buttons[1] == 8));
    auto prior = std::fopen(path, "w");
    REQUIRE(prior);
    std::fputs("v1 2 4 8 -85 1 0 1\n", prior);
    std::fclose(prior);
    REQUIRE(restored.load(path));
    CHECK(restored.performance);
    CHECK(restored.backgroundDim == Controls::defaultDim);
    controls.buttons[1] = 4;
    REQUIRE(controls.save(path));
    REQUIRE((!restored.load(path) && restored.buttons[1] == 8));
    auto legacy = std::fopen(path, "w");
    REQUIRE(legacy);
    std::fputs("v1 1 0 1\n", legacy);
    std::fclose(legacy);
    REQUIRE((restored.load(path) && restored.offset == 0 && restored.mode == Mode::Touch && !restored.noFail));
    std::remove(path);
}
