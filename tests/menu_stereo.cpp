#include <doctest/doctest.h>
#include "graphics/StereoView.hpp"

using namespace practice;

TEST_CASE("Menu stereo - information, badge and grade rise in order above song artwork")
{
    for (float depth : {.25f, .5f, 1.f}) {
        StereoView left(true, -depth), right(true, depth);
        CHECK(left.backgroundShift() < 0);
        CHECK(left.hudShift() > 0);
        CHECK(left.hudShift() < left.badgeShift());
        CHECK(left.badgeShift() < left.letterShift());
        CHECK(left.backgroundShift() == -right.backgroundShift());
        CHECK(left.hudShift() == -right.hudShift());
        CHECK(left.badgeShift() == -right.badgeShift());
        CHECK(left.letterShift() == -right.letterShift());
        CHECK(left.letterShift() == depth * StereoView(true, -1).letterShift());
    }
}

TEST_CASE("Menu stereo - flat results keep the original score and grade positions")
{
    for (auto view : {StereoView(true), StereoView(false, 1), StereoView(false, -1)}) {
        CHECK(view.hudShift() == 0);
        CHECK(view.badgeShift() == 0);
        CHECK(view.letterShift() == 0);
    }
}
