#include <doctest/doctest.h>
#include "graphics/HitArt.hpp"
#include "gameplay/Spinner.hpp"
#include <algorithm>
#include <cmath>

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

TEST_CASE("Hit artwork - combined sprites preserve rim clarity, combo colour and follow feedback")
{
    auto alpha = [](hit::Layer layer, float x) { return hit::pixel(layer, x, 0) & 255; };
    for (auto layer : {hit::Head, hit::NextHead, hit::Ball}) {
        CHECK(alpha(layer, 31.5f) == 0);
        CHECK(alpha(layer, 27) == 255);
        CHECK(alpha(layer, 24.5f) == 255);
        CHECK(alpha(layer, 20) < 255);
        CHECK(alpha(layer, 0) == alpha(hit::Gloss, 0));
        CHECK((hit::pixel(layer, 27, 0) >> 24) < 32);
    }
    CHECK(hit::pixel(hit::NextHead, 24.5f, 0) > hit::pixel(hit::Head, 24.5f, 0));
    CHECK(alpha(hit::Reach, 0) == 36);
    CHECK(alpha(hit::Reach, 54) == 36);
    CHECK(alpha(hit::Reach, 56) == 255);
    CHECK(alpha(hit::Reach, 59) == 0);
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

TEST_CASE("Hit artwork - straight slider strokes connect the targets and arrows face inward")
{
    Slider line;
    REQUIRE(line.build({}, "L|250:0", 2, 250, .5, 100));
    Point origin{40, 80};
    hit::Stroke stroke(line, origin, true);
    REQUIRE(stroke.count >= 2);
    REQUIRE(stroke.count <= int(stroke.points.size()));
    CHECK(distanceSquared(stroke.points[0], screen(origin, true)) == 0);
    CHECK(distanceSquared(stroke.points[stroke.count - 1], screen({290, 80}, true)) < .001f);
    for (int segment = 1; segment < stroke.count; ++segment) {
        CHECK(stroke.points[segment].vertical == doctest::Approx(stroke.points[0].vertical));
        CHECK(stroke.points[segment].horizontal > stroke.points[segment - 1].horizontal);
    }
    CHECK(stroke.inward(false).horizontal == doctest::Approx(1));
    CHECK(stroke.inward(true).horizontal == doctest::Approx(-1));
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
    hit::Stroke stroke(curve, origin, false);
    REQUIRE(stroke.count >= 2);
    REQUIRE(stroke.count <= int(stroke.points.size()));
    constexpr int referenceIntervals = 32;
    CHECK(stroke.count <= referenceIntervals);
    CHECK(distanceSquared(stroke.points[0], screen(origin, false)) == 0);
    CHECK(distanceSquared(stroke.points[stroke.count - 1], screen(curve.at(origin, 1), false)) == 0);
    CHECK(distanceSquared({}, stroke.inward(true)) == doctest::Approx(1));
    CHECK(distanceSquared({}, stroke.inward(false)) == doctest::Approx(1));
    for (int sample = 0; sample <= referenceIntervals; ++sample) {
        Point p = screen(curve.at(origin, float(sample) / referenceIntervals), false);
        float best = 1e6f;
        for (int i = 1; i < stroke.count; ++i) {
            Point a = stroke.points[i - 1], b = stroke.points[i];
            float dx = b.horizontal - a.horizontal, dy = b.vertical - a.vertical;
            float squaredLength = distanceSquared(a, b);
            REQUIRE(squaredLength > 0);
            float t = ((p.horizontal - a.horizontal) * dx + (p.vertical - a.vertical) * dy) / squaredLength;
            t = std::clamp(t, 0.f, 1.f);
            best = std::min(best, distanceSquared(p, {a.horizontal + dx * t, a.vertical + dy * t}));
        }
        CHECK(best <= .2501f);
    }
}

TEST_CASE("Slider strokes - preserve a retraced section and point arrows into the stroke")
{
    Slider path;
    path.path = {{0, 0}, {50, 0}, {100, 0}, {75, 0}, {25, 0}};
    const hit::Stroke stroke(path, {}, true);
    REQUIRE(stroke.count >= 3);
    REQUIRE(stroke.count <= int(stroke.points.size()));
    const auto end = stroke.points.begin() + stroke.count;
    Point turn = screen({100, 0}, true);
    CHECK(std::any_of(stroke.points.begin() + 1, end - 1,
                      [&](Point point) { return distanceSquared(point, turn) < .001f; }));
    CHECK(distanceSquared(*(end - 1), screen({25, 0}, true)) < .001f);
    CHECK(stroke.inward(false).horizontal > 0);
    CHECK(stroke.inward(true).horizontal > 0);
}

TEST_CASE("Slider strokes - bends meet without cracks and sharp turns stay round")
{
    // A shallow bend followed by a right angle. The outer edges must meet
    // even for the widest tracks and in either direction of curvature.
    for (float sign : {-1.f, 1.f}) {
        Slider path;
        path.path = {{0, 0}, {80, 0}, {160, 20 * sign}, {160, 100 * sign}};
        hit::Stroke stroke(path, {10, 180}, true);
        REQUIRE(stroke.count == 4);
        auto round = [&](int index) {
            auto end = stroke.caps.begin() + stroke.capCount;
            return std::find(stroke.caps.begin(), end, index) != end;
        };
        CHECK(round(0));
        CHECK(round(2));
        CHECK(round(3));
        REQUIRE_FALSE(round(1));
        Point b = stroke.points[1], c = stroke.points[2];
        float length = std::sqrt(distanceSquared(b, c));
        float dx = (c.horizontal - b.horizontal) / length, dy = (c.vertical - b.vertical) / length;
        for (float r : {6.f, 20.f, 36.f}) {
            Point incoming{r * stroke.before[1].horizontal, r * (stroke.before[1].vertical - sign)};
            Point outgoing{r * (stroke.after[1].horizontal + sign * dy), r * (stroke.after[1].vertical - sign * dx)};
            CHECK(distanceSquared(incoming, outgoing) < .0001f);
            CHECK(distanceSquared({}, incoming) <= (r + .5f) * (r + .5f));
        }
    }
}

TEST_CASE("Slider textures - wide and tall curves leave a transparent filtering margin")
{
    Slider path;
    path.path = {{0, 0}, {100, 290}, {240, 20}, {410, 270}};
    for (bool top : {false, true}) {
        hit::Stroke stroke(path, {51, 47}, top);
        for (float radius : {6.f, 23.f, 34.f}) {
            auto b = hit::TrackBounds::fit(stroke, radius);
            REQUIRE(b.texWidth <= b.cellWidth);
            REQUIRE(b.texHeight <= b.cellHeight);
            // Include the shadow and worst-case miter, then allow a full
            // clear texel at each edge even when scaled to fit the target.
            float edge = radius + 1.4f + .5f;
            float dx = float(b.width) / b.texWidth, dy = float(b.height) / b.texHeight;
            for (int i = 0; i < stroke.count; ++i) {
                Point p = stroke.points[i];
                CHECK(p.horizontal - edge >= b.left + dx);
                CHECK(p.horizontal + edge <= b.left + b.width - dx);
                CHECK(p.vertical - edge >= b.top + dy);
                CHECK(p.vertical + edge <= b.top + b.height - dy);
            }
        }
    }
}

TEST_CASE("Slider textures - trimming empty areas keeps the entire rim across joins and reversals")
{
    Slider path;
    path.path = {{0, 0}, {410, 260}, {410, 130}, {230, 90}, {0, 0}};
    hit::Stroke stroke(path, {40, 60}, true);
    constexpr float radius = 20;
    auto b = hit::TrackBounds::fit(stroke, radius);
    hit::TrackBounds::Bands bands;
    int count = b.split(stroke, radius, bands);
    REQUIRE(count > 1);
    int edge = 0;
    for (int i = 0; i < count; ++i) {
        auto part = bands[i];
        REQUIRE(part.x == edge);
        REQUIRE(part.y >= 0);
        REQUIRE(part.y + part.height <= b.height);
        edge += part.width;
    }
    REQUIRE(edge == b.width);
    for (int i = 1; i < stroke.count; ++i) {
        Point a = stroke.points[i - 1], z = stroke.points[i];
        for (int step = 0; step <= 50; ++step) {
            Point p{a.horizontal + (z.horizontal - a.horizontal) * step / 50 - b.left,
                    a.vertical + (z.vertical - a.vertical) * step / 50 - b.top};
            for (int angle = 0; angle < 32; ++angle) {
                Point rim = hit::orbit(p, radius + 3, angle * .19634954f);
                auto visible = [&](const hit::TrackBounds::Band& band) {
                    return rim.horizontal >= band.x && rim.horizontal < band.x + band.width &&
                           rim.vertical >= band.y && rim.vertical < band.y + band.height;
                };
                REQUIRE(std::any_of(bands.begin(), bands.begin() + count, visible));
            }
        }
    }
}

TEST_CASE("Slider strokes - cached geometry follows screen, note and chart changes")
{
    Slider horizontal, vertical;
    REQUIRE(horizontal.build({}, "L|100:0", 1, 100, .5, 100));
    REQUIRE(vertical.build({16, 20}, "L|16:120", 1, 100, .5, 100));
    hit::StrokeCache cache;
    auto checkPlacement = [](const hit::Stroke& stroke, Point start, Point finish) {
        REQUIRE(stroke.count >= 2);
        REQUIRE(stroke.count <= int(stroke.points.size()));
        CHECK(distanceSquared(stroke.points[0], start) < .001f);
        CHECK(distanceSquared(stroke.points[stroke.count - 1], finish) < .001f);
    };
    checkPlacement(cache.get(0, horizontal, {}, true), {40, 0}, {102.5f, 0});
    checkPlacement(cache.get(0, horizontal, {}, false), {}, {62.5f, 0});
    int laterNote = hit::StrokeCache::capacity;
    checkPlacement(cache.get(laterNote, vertical, {16, 20}, false), {10, 12.5f}, {10, 75});
    cache.clear();
    checkPlacement(cache.get(laterNote, horizontal, {}, false), {}, {62.5f, 0});
}
