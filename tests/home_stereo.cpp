#include <doctest/doctest.h>
#include "graphics/HomeStereo.hpp"

using namespace practice::home;

TEST_CASE("Home stereo - mesh covers both views without folded triangles")
{
    for (float eye : {-1.f, 0.f, 1.f}) {
        for (int row : rows) {
            CAPTURE(eye);
            CAPTURE(row);
            float previous = -100;
            for (int column : columns) {
                CAPTURE(column);
                float offset = disparity(column, row);
                REQUIRE(offset > recordDepth);
                float position = column * (1 + margin / 200) - margin + eye * offset;
                REQUIRE(position > previous);
                if (!column)
                    CHECK(position <= 0);
                previous = position;
            }
            CHECK(previous >= 400);
        }
    }
}

TEST_CASE("Home stereo - wires stay straight along their supports")
{
    for (int column : {47, 82}) {
        for (int row : rows) {
            if (row <= 110)
                CHECK(disparity(column, row) == disparity(column, 0));
        }
    }
    CHECK(disparity(47, 65) < disparity(82, 104));
    CHECK(disparity(47, 135) < disparity(82, 135));
    CHECK(disparity(320, 210) < disparity(320, 195));
    CHECK(disparity(320, 195) < disparity(320, 182));
    CHECK(disparity(320, 182) < disparity(320, 130));
}

TEST_CASE("Home stereo - the white wordmark projects forward and the record stays behind")
{
    CHECK(faceDepth < 0);
    CHECK(recordDepth > 0);
    CHECK(letterAlpha(130, 105, 0xffffffff) == 255);
    CHECK(letterAlpha(130, 105, 0xffffff00) == 0);
    CHECK(letterAlpha(190, 99, 0xff208bff) == 0);
    CHECK(letterAlpha(190, 99, 0x0b1950ff) == 0);
    CHECK(letterAlpha(177, 56, 0xffffffff) == 0);
    CHECK(letterAlpha(298, 137, 0xffffffff) == 0);
}
