#include "graphics/HitArt.hpp"
#include <algorithm>
#include <cmath>

namespace practice::hit {

static float coverage(float amount)
{
    return std::clamp(amount, 0.f, 1.f);
}

std::uint32_t pixel(Layer layer, float x, float y)
{
    float radius = (layer == Ring ? 64 : 32) * radiusRatio;
    float distance = std::sqrt(x * x + y * y);
    float edge = radius - distance;
    float alpha = 0;
    std::uint32_t rgb = 0xffffff00;
    switch (layer) {
    case Ring:
    case SmallRing:
        alpha = coverage(1.55f - std::abs(edge));
        break;
    case Disc:
        alpha = coverage(edge + .5f);
        break;
    case Gloss: {
        float shine = coverage(1 - (x * x + (y + 17) * (y + 17) * 5) / 420);
        float shade = (.28f + .44f * coverage(edge / 12)) * coverage((edge - 2) / 3);
        float light = shine * .95f - shade;
        if (light < 0)
            rgb = 0x090c2500;
        alpha = std::abs(light) * coverage(edge);
        break;
    }
    case Glow:
        alpha = coverage(1 - distance / radius);
        alpha *= alpha;
        break;
    }
    return rgb | std::uint32_t(alpha * 255);
}

float largeRingWeight(float radius)
{
    return coverage((radius - 28) / 16);
}

float burst(int age)
{
    return age < 0 ? 0 : coverage(1 - age / 180.f);
}

}
