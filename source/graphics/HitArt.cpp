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

Stroke::Stroke(const Slider& path, Point origin, bool top)
{
    int segments = std::min(32, int(path.path.size()) - 1);
    points[count++] = screen(origin, top);
    for (int i = 1; i <= segments; ++i) {
        Point point = screen(path.at(origin, float(i) / segments), top);
        if (count >= 2) {
            Point a = points[count - 2], b = points[count - 1];
            float dx = point.horizontal - a.horizontal, dy = point.vertical - a.vertical;
            float cross = dx * (b.vertical - a.vertical) - dy * (b.horizontal - a.horizontal);
            float dot = dx * (b.horizontal - a.horizontal) + dy * (b.vertical - a.vertical);
            float lengthSquared = dx * dx + dy * dy;
            if (dot > 0 && dot < lengthSquared && cross * cross < .0001f * lengthSquared)
                --count;
        }
        points[count++] = point;
    }
}

Point Stroke::inward(bool atEnd) const
{
    Point tip = points[atEnd ? count - 1 : 0];
    for (int i = 1; i < count; ++i) {
        Point back = points[atEnd ? count - 1 - i : i];
        float length = std::sqrt(distanceSquared(tip, back));
        if (length > .01f)
            return {(back.horizontal - tip.horizontal) / length, (back.vertical - tip.vertical) / length};
    }
    return {1, 0};
}

Point orbit(Point center, float radius, float angle)
{
    return {center.horizontal + radius * std::cos(angle), center.vertical + radius * std::sin(angle)};
}

}
