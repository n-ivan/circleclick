#include <doctest/doctest.h>
#include "graphics/GameplayView.hpp"

using namespace practice;

TEST_CASE("Gameplay stereo - aim stays fixed as rings approach and hits rise")
{
    for (float depth : {.25f, .5f, 1.f}) {
        GameplayView left(true, -depth), right(true, depth);
        for (Point logical : {Point{0, 0}, playfieldCenter, Point{512, 384}}) {
            Point center = screen(logical, true);
            CHECK(distanceSquared(left.target(logical), center) == 0);
            CHECK(distanceSquared(right.target(logical), center) == 0);
            CHECK(distanceSquared(left.approach(center, 0), center) == 0);
            CHECK(distanceSquared(right.hit(center, 0), center) == 0);
            CHECK(left.approach(center, 1).horizontal > left.approach(center, .5f).horizontal);
            CHECK(right.approach(center, .5f).horizontal < center.horizontal);
            CHECK(left.hit(center, 180).horizontal > left.hit(center, 90).horizontal);
            CHECK(right.hit(center, 90).horizontal < center.horizontal);
        }
        CHECK(left.backgroundShift() < left.trackShift());
        CHECK(left.trackShift() < 0);
        CHECK(left.hudShift() > 0);
        CHECK(left.trackShift() == -right.trackShift());
        CHECK(left.hudShift() == -right.hudShift());
        for (auto view : {left, right}) {
            CHECK(view.backgroundShift() - view.overscan() <= 0);
            CHECK(view.backgroundShift() + view.overscan() >= 0);
        }
    }
}

TEST_CASE("Gameplay stereo - slider off and lower screen preserve flat geometry")
{
    for (auto view : {GameplayView(true), GameplayView(false, 1), GameplayView(false, -1)}) {
        Point center = view.target(playfieldCenter);
        CHECK(center.horizontal == (view.top ? 200 : 160));
        CHECK(view.overscan() == 0);
        CHECK(view.backgroundShift() == 0);
        CHECK(view.hudShift() == 0);
        CHECK(view.trackShift() == 0);
        CHECK(distanceSquared(view.approach(center, 1), center) == 0);
        CHECK(distanceSquared(view.hit(center, 180), center) == 0);
    }
}
