#pragma once

#include "gameplay/Slider.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace practice::hit {

enum Layer { Ring, SmallRing, Disc, Gloss, Glow, Reach, Head, NextHead, Ball };
constexpr float radiusRatio = .875f;
std::uint32_t pixel(Layer layer, float x, float y);
float largeRingWeight(float radius);
float burst(int age);

struct Stroke {
    std::array<Point, 33> points;
    // Offsets per unit radius; zero at endpoints and round joins.
    std::array<Point, 33> before{}, after{};
    std::array<int, 33> caps{};
    int count = 0, capCount = 0;
    Stroke(const Slider& path, Point origin, bool top);
    Point inward(bool atEnd) const;
};

// A cropped track occupies one cell of the GPU cache. Store the bounds in
// screen pixels, separately from the (possibly downscaled) texture extent.
struct TrackBounds {
    static constexpr int cellWidth = 256, cellHeight = 128;
    int left, top, width, height;
    int texWidth, texHeight;
    static TrackBounds fit(const Stroke& stroke, float radius);
    struct Band { int x, y, width, height; };
    using Bands = std::array<Band, 8>;
    int split(const Stroke& stroke, float radius, Bands& bands) const;
};

class StrokeCache {
public:
    static constexpr int capacity = 16;
    const Stroke& get(int index, const Slider& path, Point origin, bool top);
    void clear();

private:
    struct Entry {
        int index = -1;
        bool top = false;
        std::optional<Stroke> stroke;
    };
    std::vector<Entry> entries{capacity};
};

Point orbit(Point center, float radius, float angle);

}
