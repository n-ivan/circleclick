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
    float radius = (layer == Ring || layer == Reach ? 64 : 32) * radiusRatio;
    float distance = std::sqrt(x * x + y * y);
    float edge = radius - distance;
    float alpha = 0;
    std::uint32_t rgb = 0xffffff00;
    switch (layer) {
    case Ring:
    case SmallRing:
        alpha = coverage(1.55f - std::abs(edge));
        break;
    case Reach: {
        // The follow disc and its ring have the same tint. Composite their
        // alpha here so a moving slider needs only one pass for both.
        float ring = coverage(1.55f - std::abs(edge));
        alpha = ring + (1 - ring) * coverage(edge + .5f) * (36.f / 255);
        break;
    }
    case Head:
    case NextHead:
    case Ball: {
        // Bake the dark outline, light rim and gloss over a transparent
        // centre. The combo colour underneath remains chart-specific.
        float rim = layer == Ball ? radius * (.74f / .81f) : radius / 1.09f;
        float inner = layer == Ball ? radius * (.63f / .81f) : rim * .91f;
        if (distance < inner - .5f)
            return pixel(Gloss, x * 28 / inner, y * 28 / inner);
        float light = coverage(rim - distance + .5f);
        auto channel = [light](int dark, int bright) { return std::uint32_t(dark + (bright - dark) * light); };
        rgb = channel(9, layer == Head ? 197 : 255) << 24 |
              channel(12, layer == Head ? 205 : 255) << 16 |
              channel(34, layer == Head ? 234 : 255) << 8;
        alpha = coverage(edge + .5f) * coverage(distance - inner + .5f);
        break;
    }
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

    // Extend adjacent rectangles to their outer intersection instead of
    // stamping four full discs at every gentle bend. At the largest track
    // radius (CS0 + shadow < 36 px), limit miter overshoot to half a pixel.
    caps[capCount++] = 0;
    for (int i = 1; i + 1 < count; ++i) {
        Point a = points[i - 1], b = points[i], c = points[i + 1];
        float in = std::sqrt(distanceSquared(a, b)), out = std::sqrt(distanceSquared(b, c));
        if (in > .1f && out > .1f) {
            Point u{(b.horizontal - a.horizontal) / in, (b.vertical - a.vertical) / in};
            Point v{(c.horizontal - b.horizontal) / out, (c.vertical - b.vertical) / out};
            float cosine = u.horizontal * v.horizontal + u.vertical * v.vertical;
            // sec(turn / 2) <= 36.5 / 36
            if (cosine >= 2 * (36.f / 36.5f) * (36.f / 36.5f) - 1) {
                float extension = std::abs(u.horizontal * v.vertical - u.vertical * v.horizontal) / (1 + cosine);
                before[i] = {extension * u.horizontal, extension * u.vertical};
                after[i] = {-extension * v.horizontal, -extension * v.vertical};
                continue;
            }
        }
        caps[capCount++] = i;
    }
    caps[capCount++] = count - 1;
}

TrackBounds TrackBounds::fit(const Stroke& stroke, float radius)
{
    Point low = stroke.points[0], high = low;
    for (int i = 1; i < stroke.count; ++i) {
        Point p = stroke.points[i];
        low.horizontal = std::min(low.horizontal, p.horizontal);
        low.vertical = std::min(low.vertical, p.vertical);
        high.horizontal = std::max(high.horizontal, p.horizontal);
        high.vertical = std::max(high.vertical, p.vertical);
    }
    // Shadow, miter overshoot and a transparent gutter for linear filtering.
    float pad = radius + 5;
    int left = int(std::floor(low.horizontal - pad)), top = int(std::floor(low.vertical - pad));
    int width = int(std::ceil(high.horizontal + pad)) - left;
    int height = int(std::ceil(high.vertical + pad)) - top;
    return {left, top, width, height, std::min(width, cellWidth), std::min(height, cellHeight)};
}

int TrackBounds::split(const Stroke& stroke, float radius, Bands& bands) const
{
    // Screen-pixel boundaries keep adjacent quads aligned in both eyes.
    // Bound each column using the centreline expanded by the entire rim,
    // including the same filtering margin as the full texture.
    if (width * height >= 16000 && width >= 120) {
        float pad = radius + 5;
        int area = 0;
        for (int i = 0; i < int(bands.size()); ++i) {
            int x0 = i * width / int(bands.size()), x1 = (i + 1) * width / int(bands.size());
            float start = left + x0, end = left + x1;
            float lo = height, hi = 0;
            for (int j = 1; j < stroke.count; ++j) {
                Point a = stroke.points[j - 1], b = stroke.points[j];
                if (a.horizontal > b.horizontal)
                    std::swap(a, b);
                float gap = std::max({0.f, start - b.horizontal, a.horizontal - end});
                if (gap >= pad)
                    continue;
                float reach = std::sqrt(pad * pad - gap * gap);
                float y0 = a.vertical - top, y1 = b.vertical - top;
                float dx = b.horizontal - a.horizontal;
                if (dx > .01f) {
                    float slope = (y1 - y0) / dx;
                    y0 += slope * std::max(0.f, start - pad - a.horizontal);
                    y1 -= slope * std::max(0.f, b.horizontal - end - pad);
                }
                lo = std::min(lo, std::min(y0, y1) - reach);
                hi = std::max(hi, std::max(y0, y1) + reach);
            }
            int y = std::max(0, int(std::floor(lo)));
            int h = std::min(height, int(std::ceil(hi))) - y;
            if (h <= 0)
                break;
            bands[i] = {x0, y, x1 - x0, h};
            area += (x1 - x0) * h;
            // Require a substantial saving per extra quad before splitting.
            if (x1 == width && width * height - area >= 512 * (int(bands.size()) - 1))
                return int(bands.size());
        }
    }
    // Short or tightly coiled tracks cost fewer vertices as one quad.
    bands[0] = {0, 0, width, height};
    return 1;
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
