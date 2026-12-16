#pragma once

#include "gameplay/Slider.hpp"
#include <array>
#include <cstdint>

namespace practice::hit {

enum Layer { Ring, SmallRing, Disc, Gloss, Glow };
constexpr float radiusRatio = .875f;
std::uint32_t pixel(Layer layer, float x, float y);
float largeRingWeight(float radius);
float burst(int age);

struct Stroke {
    std::array<Point, 33> points;
    int count = 0;
    Stroke(const Slider& path, Point origin, bool top);
    Point inward(bool atEnd) const;
};

Point orbit(Point center, float radius, float angle);

}
