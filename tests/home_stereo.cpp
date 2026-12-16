#include <doctest/doctest.h>
#include "graphics/HomeStereo.hpp"

using namespace practice::home;

TEST_CASE("Home stereo - no exposed edges or reversed scenery in either eye")
{
    for (float eye : {-1.f, 0.f, 1.f}) {
        for (auto layer : {Sky, City, Rail, Blossoms}) {
            const auto& plate = layers[layer];
            for (float v : {0.f, .5f, .7f, 1.f}) {
                auto x = [&](int pixel) {
                    return plate.left + pixel + eye * disparity(layer, float(pixel) / plate.width, v);
                };
                if (layer != Rail)
                    CHECK(x(0) <= 0);
                if (layer != Blossoms)
                    CHECK(x(plate.width) >= 400);
                for (int i = 1; i <= plate.width; ++i)
                    if (x(i) <= x(i - 1))
                        FAIL("Scene folds over itself");
            }
        }
    }
}

TEST_CASE("Home stereo - the train approaches from the skyline behind the blossoms")
{
    CHECK(disparity(Sky, .70f, .69f) > disparity(City, .5f, 0));
    CHECK(disparity(City, .5f, 1) > disparity(Rail, 0, .5f));
    CHECK(disparity(Rail, 0, .5f) > disparity(Rail, 1, .5f));
    CHECK(disparity(Rail, 1, .5f) > disparity(Blossoms, 0, 0));
    CHECK(disparity(Blossoms, 0, 1) > 0);
    CHECK(faceDepth < 0);
}
