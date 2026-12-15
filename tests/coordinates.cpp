#include <doctest/doctest.h>
#include "gameplay/Coordinates.hpp"

using namespace practice;

TEST_CASE("Coordinates - every tablet position maps to both screens")
{
    for (int row = 0; row < 240; ++row) {
        for (int column = 0; column < 320; ++column) {
            Point logical = fromTouch(column, row);
            REQUIRE(distanceSquared(screen(logical, true), {column + 40.f, float(row)}) < 0.001f);
            REQUIRE(distanceSquared(screen(logical, false), {float(column), float(row)}) < 0.001f);
        }
    }
}
