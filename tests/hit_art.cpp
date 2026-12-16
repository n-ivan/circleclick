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

TEST_CASE("Slider strokes - reduced curves stay within half a pixel of the original samples")
{
    Slider curve;
    REQUIRE(curve.build({90, 180}, "B|170:10|300:340|415:165", 2, 393, .104, 65));
    Point origin{90, 180};
    hit::Stroke stroke(curve, origin, true);
    REQUIRE(stroke.count < 33);
    for (int sample = 0; sample <= 32; ++sample) {
        Point p = screen(curve.at(origin, sample / 32.f), true);
        float best = 1e6f;
        for (int i = 1; i < stroke.count; ++i) {
            Point a = stroke.points[i - 1], b = stroke.points[i];
            float dx = b.horizontal - a.horizontal, dy = b.vertical - a.vertical;
            float t = ((p.horizontal - a.horizontal) * dx + (p.vertical - a.vertical) * dy) / distanceSquared(a, b);
            t = std::clamp(t, 0.f, 1.f);
            best = std::min(best, distanceSquared(p, {a.horizontal + dx * t, a.vertical + dy * t}));
        }
        CHECK(best <= .2501f);
    }
}

TEST_CASE("Slider strokes - preserve reversals and invalidate reused notes, screens and songs")
{
    Slider path;
    path.path = {{0, 0}, {50, 0}, {100, 0}, {75, 0}, {25, 0}};
    hit::StrokeCache cache;
    const auto& stroke = cache.get(0, path, {}, true);
    REQUIRE(stroke.count == 3);
    CHECK(stroke.points[1].horizontal == screen({100, 0}, true).horizontal);
    CHECK(cache.get(0, path, {}, false).points[0].horizontal == 0);
    CHECK(cache.get(hit::StrokeCache::capacity, path, {16, 0}, false).points[0].horizontal == 10);
    cache.clear();
    CHECK(cache.get(hit::StrokeCache::capacity, path, {}, false).points[0].horizontal == 0);
}
