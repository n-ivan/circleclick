#include <doctest/doctest.h>
#include "input/Controls.hpp"
#include "gameplay/Chart.hpp"
#include <cstdio>

using namespace practice;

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
    controls.buttons[1] = 8;
    const char* path = "build/test-controls.cfg";
    REQUIRE(controls.save(path));
    Controls restored;
    REQUIRE(restored.load(path));
    REQUIRE((restored.offset == -85 && restored.noFail && restored.menuMusicPaused));
    CHECK(restored.performance);
    CHECK(restored.backgroundDim == 40);
    CHECK(restored.musicVolume == 35);
    CHECK(restored.hitVolume == 0);
    auto previous = std::fopen(path, "w");
    REQUIRE(previous);
    std::fputs("v1 2 4 8 -85 1\n", previous);
    std::fclose(previous);
    REQUIRE((restored.load(path) && !restored.menuMusicPaused && restored.noFail));
    CHECK(restored.musicVolume == 100);
    CHECK(restored.hitVolume == 100);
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
