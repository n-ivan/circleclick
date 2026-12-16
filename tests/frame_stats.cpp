#include <doctest/doctest.h>
#include "graphics/FrameStats.hpp"

using namespace practice;

TEST_CASE("Frame stats - live rate responds immediately and the average covers the last 30 intervals")
{
    FrameStats stats;
    stats.sample(0, 6000);
    CHECK(stats.fps == 0);
    for (int i = 1; i <= 30; ++i)
        stats.sample(i * 100, 6000);
    CHECK(stats.fps == 60);
    CHECK(stats.averageFps == 60);
    stats.sample(3200, 6000);
    CHECK(stats.fps == 30);
    CHECK(stats.averageFps == doctest::Approx(180000.0 / 3100));
    CHECK(stats.averageMs == doctest::Approx(3100.0 / 180));
    stats.sample(3200, 6000);
    CHECK(stats.fps == 30);
    for (int i = 1; i <= 30; ++i)
        stats.sample(3200 + i * 100, 6000);
    CHECK(stats.averageFps == 60);
}
