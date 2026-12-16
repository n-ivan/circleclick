#include <doctest/doctest.h>
#include "graphics/HitArt.hpp"
#include "gameplay/Spinner.hpp"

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

TEST_CASE("Hit artwork - straight sliders reduce to one segment and arrows face inward")
{
    Slider line;
    REQUIRE(line.build({}, "L|250:0", 2, 250, .5, 100));
    Point origin{40, 80};
    hit::Stroke stroke(line, origin, true);
    REQUIRE(stroke.count == 2);
    CHECK(distanceSquared(stroke.points[0], screen(origin, true)) == 0);
    CHECK(distanceSquared(stroke.points[1], screen(line.at(origin, 1), true)) == 0);
    CHECK(stroke.inward(false).horizontal == doctest::Approx(1));
    CHECK(stroke.inward(true).horizontal == doctest::Approx(-1));
}

TEST_CASE("Hit artwork - curved strokes are bounded and match both slider endpoints")
{
    Slider curve;
    REQUIRE(curve.build({}, "B|80:200|240:-150|400:0", 2, 420, .5, 80));
    Point origin{60, 170};
    hit::Stroke stroke(curve, origin, false);
    REQUIRE(stroke.count > 2);
    REQUIRE(stroke.count <= 33);
    CHECK(distanceSquared(stroke.points[0], screen(origin, false)) == 0);
    CHECK(distanceSquared(stroke.points[stroke.count - 1], screen(curve.at(origin, 1), false)) == 0);
    CHECK(distanceSquared({}, stroke.inward(true)) == doctest::Approx(1));
    CHECK(distanceSquared({}, stroke.inward(false)) == doctest::Approx(1));
}

TEST_CASE("Hit artwork - spinner marker follows the stylus and stays put on lift")
{
    Spinner spin;
    spin.begin(2000, 5);
    for (float angle : {0.f, 1.2f, -2.4f, 3.1f}) {
        Point cursor = hit::orbit(Spinner::center, 100, angle);
        spin.sample(100, cursor, true);
        CHECK(distanceSquared(hit::orbit(Spinner::center, 100, spin.angle()), cursor) < .001f);
        spin.sample(110, {}, false);
        CHECK(distanceSquared(hit::orbit(Spinner::center, 100, spin.angle()), cursor) < .001f);
    }
}
