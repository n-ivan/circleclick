#include <doctest/doctest.h>
#include "gameplay/Chart.hpp"
#include "spin_point.hpp"

using namespace practice;

TEST_CASE("Spinners - difficulty, direction changes and tracking resets")
{
    Spinner spin;
    spin.begin(2000, 0);
    REQUIRE(spin.required == 3);
    spin.begin(2000, 10);
    REQUIRE(spin.required == 7);
    spin.begin(2000, 5);
    REQUIRE(spin.required == 5);
    for (int frame = 0; frame <= 32; ++frame)
        spin.sample(frame * 16, spinPoint(frame / 32.f), true);
    REQUIRE(spin.turns == 1);
    for (int frame = 1; frame <= 32; ++frame)
        spin.sample((frame + 32) * 16, spinPoint(-frame / 32.f), true);
    REQUIRE(spin.turns == 2);
    spin.sample(1040, {}, false);
    spin.sample(1056, spinPoint(.5f), true);
    spin.sample(1072, Spinner::center, true);
    spin.sample(1088, spinPoint(0), true);
    REQUIRE(std::abs(spin.progress() - .4f) < .001f);
}

TEST_CASE("Spinners - bonus turns and stylus lift")
{
    Beatmap map;
    map.notes = {{Spinner::center, 100, 1, 0, 0, -1, 2000}};
    Chart chart;
    chart.use(map);
    REQUIRE(chart.end == 2600);
    for (int frame = 0; frame <= 125; ++frame)
        chart.update(100 + frame * 16, spinPoint(frame / 12.f), 0, true, true);
    REQUIRE((chart.perfect == 1 && chart.bonus == 3000 && chart.score() == 3300 && chart.accuracy() == 100));
    Chart lifted;
    lifted.use(map);
    for (int frame = 0; frame <= 125; ++frame)
        lifted.update(100 + frame * 16, spinPoint(frame / 12.f), 0, true, false);
    REQUIRE((lifted.misses() == 1 && lifted.combo == 0));
}
