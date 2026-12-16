#pragma once

#include <cstdint>

namespace practice::hit {

enum Layer { Ring, SmallRing, Disc, Gloss, Glow };
constexpr float radiusRatio = .875f;
std::uint32_t pixel(Layer layer, float x, float y);
float largeRingWeight(float radius);
float burst(int age);

}
