#include <doctest/doctest.h>
#include "graphics/HitArt.hpp"

using namespace practice;

TEST_CASE("Hit artwork - transparent tile edges, centered rims and a dark number backing")
{
    auto alpha = [](hit::Layer layer, float x, float y) { return hit::pixel(layer, x, y) & 255; };
    for (auto layer : {hit::Ring, hit::SmallRing, hit::Disc, hit::Gloss, hit::Glow}) {
        float half = layer == hit::Ring ? 64 : 32;
        CHECK(alpha(layer, half - .5f, 0) == 0);
        CHECK(alpha(layer, 0, half - .5f) == 0);
    }
    for (auto ring : {hit::Ring, hit::SmallRing}) {
        float radius = (ring == hit::Ring ? 64 : 32) * hit::radiusRatio;
        CHECK(alpha(ring, radius, 0) == 255);
        CHECK(alpha(ring, 0, 0) == 0);
        CHECK(alpha(ring, 0, -radius) == 255);
    }
    CHECK(alpha(hit::Disc, 0, 0) == 255);
    CHECK(alpha(hit::Glow, 0, 0) > alpha(hit::Glow, 14, 0));
    CHECK((hit::pixel(hit::Gloss, 0, 0) >> 24) < 32);
    CHECK((hit::pixel(hit::Gloss, 0, -17) >> 24) == 255);
}

TEST_CASE("Hit artwork - ring transitions and hit bursts are bounded")
{
    CHECK(hit::largeRingWeight(6) == 0);
    CHECK(hit::largeRingWeight(36) == .5f);
    CHECK(hit::largeRingWeight(136) == 1);
    CHECK(hit::burst(-1) == 0);
    CHECK(hit::burst(0) == 1);
    CHECK(hit::burst(90) == .5f);
    CHECK(hit::burst(180) == 0);
}
