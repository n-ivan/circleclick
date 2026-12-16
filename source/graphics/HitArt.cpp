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
    std::array<Point, 33> samples;
    samples[0] = screen(origin, top);
    for (int i = 1; i <= segments; ++i)
        samples[i] = screen(path.at(origin, float(i) / segments), top);

    // Merge short chords only when every skipped sample stays within half
    // a screen pixel of the new segment. Keep reversals and both endpoints.
    points[count++] = samples[0];
    int first = 0;
    for (int end = 2; end <= segments; ++end) {
        Point a = samples[first], b = samples[end];
        float dx = b.horizontal - a.horizontal, dy = b.vertical - a.vertical;
        float lengthSquared = dx * dx + dy * dy;
        float previous = 0;
        for (int i = first + 1; i < end; ++i) {
            float x = samples[i].horizontal - a.horizontal, y = samples[i].vertical - a.vertical;
            float dot = x * dx + y * dy;
            float cross = x * dy - y * dx;
            if (dot <= previous || dot >= lengthSquared || cross * cross > .25f * lengthSquared) {
                first = end - 1;
                points[count++] = samples[first];
                break;
            }
            previous = dot;
        }
    }
    points[count++] = samples[segments];
}

const Stroke& StrokeCache::get(int index, const Slider& path, Point origin, bool top)
{
    auto& entry = entries[index % capacity];
    if (entry.index != index || entry.top != top) {
        entry.index = index;
        entry.top = top;
        entry.stroke.emplace(path, origin, top);
    }
    return *entry.stroke;
}

void StrokeCache::clear()
{
    for (auto& entry : entries)
        entry.index = -1;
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
