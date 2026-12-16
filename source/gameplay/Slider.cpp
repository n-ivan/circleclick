#include "gameplay/Slider.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace practice {
namespace {

Point interpolate(Point first, Point second, float amount)
{
    return {first.horizontal + (second.horizontal - first.horizontal) * amount,
            first.vertical + (second.vertical - first.vertical) * amount};
}

void bezier(const Point* points, int count, std::vector<Point>& output)
{
    if (count < 2)
        return;
    if (count == 2) {
        output.push_back(points[1]);
        return;
    }
    std::vector<Point> work(count);
    int steps = std::min(256, count * 20);
    for (int step = 1; step <= steps; ++step) {
        std::copy_n(points, count, work.begin());
        for (int width = count - 1; width > 0; --width)
            for (int index = 0; index < width; ++index)
                work[index] = interpolate(work[index], work[index + 1], float(step) / steps);
        output.push_back(work.front());
    }
}

bool arc(Point middle, Point last, std::vector<Point>& output)
{
    float determinant = 2 * (middle.horizontal * last.vertical - middle.vertical * last.horizontal);
    if (std::abs(determinant) < .001f)
        return false;
    float midSquared = distanceSquared({}, middle);
    float endSquared = distanceSquared({}, last);
    Point center{(midSquared * last.vertical - endSquared * middle.vertical) / determinant,
                 (endSquared * middle.horizontal - midSquared * last.horizontal) / determinant};
    float radius = std::sqrt(distanceSquared(center, {}));
    float start = std::atan2(-center.vertical, -center.horizontal);
    float sweep = std::atan2(last.vertical - center.vertical, last.horizontal - center.horizontal) - start;
    if (determinant > 0 && sweep < 0)
        sweep += 6.2831853f;
    if (determinant < 0 && sweep > 0)
        sweep -= 6.2831853f;
    for (int index = 1; index <= 128; ++index) {
        float angle = start + sweep * index / 128;
        output.push_back({center.horizontal + radius * std::cos(angle), center.vertical + radius * std::sin(angle)});
    }
    return true;
}

float catmull(float before, float start, float end, float after, float amount)
{
    return start + .5f * amount * (end - before + amount * (2 * before - 5 * start + 4 * end - after +
           amount * (3 * (start - end) + after - before)));
}

bool flatten(Point origin, const char* curve, std::vector<Point>& output)
{
    if (!*curve || curve[1] != '|')
        return false;
    std::vector<Point> points{{}};
    bool segmented = false;
    for (auto token = curve + 1; token; token = std::strchr(token + 1, '|')) {
        int column, row;
        if (std::sscanf(token, "|%d:%d", &column, &row) != 2)
            return false;
        Point next{column - origin.horizontal, row - origin.vertical};
        // A repeated Bézier anchor ends one segment and starts the next.
        if ((*curve == 'B' || *curve == 'P') && distanceSquared(points.back(), next) == 0) {
            bezier(points.data(), points.size(), output);
            points.clear();
            segmented = true;
        }
        if (points.size() >= 256)
            return false;
        points.push_back(next);
    }
    if (*curve == 'L') {
        output = std::move(points);
    } else if (*curve == 'C') {
        for (size_t index = 1; index < points.size(); ++index) {
            Point before = points[index > 1 ? index - 2 : 0];
            Point start = points[index - 1], end = points[index];
            Point after = index + 1 < points.size() ? points[index + 1] : interpolate(start, end, 2);
            for (int step = 1; step <= 32; ++step) {
                float amount = step / 32.f;
                output.push_back({catmull(before.horizontal, start.horizontal, end.horizontal, after.horizontal, amount),
                                  catmull(before.vertical, start.vertical, end.vertical, after.vertical, amount)});
            }
        }
    } else if (*curve == 'P' && !segmented && points.size() == 3 && arc(points[1], points[2], output)) {
        return true;
    } else if (*curve == 'B' || *curve == 'P') {
        bezier(points.data(), points.size(), output);
    } else {
        return false;
    }
    return output.size() > 1;
}

}

bool Slider::build(Point origin, const char* curve, int repeats, double length,
                   double velocity, double tickDistance)
{
    if (!(length > 0 && length <= 8192 && velocity > 0 && tickDistance > 0) ||
        !std::isfinite(velocity) ||
        repeats < 1 || repeats > 256 || length / velocity * repeats > 600000 ||
        length / tickDistance * repeats > 8192)
        return false;
    path.clear();
    events.clear();
    edgeSamples.clear();
    std::vector<Point> vertices{{}};
    if (!flatten(origin, curve, vertices))
        return false;
    std::vector<double> distances{0};
    for (size_t index = 1; index < vertices.size(); ++index)
        distances.push_back(distances.back() + std::sqrt(distanceSquared(vertices[index - 1], vertices[index])));
    if (distances.back() <= 0)
        return false;
    while (distances.size() > 2 && distances.back() == distances[distances.size() - 2])
        distances.pop_back();
    int steps = int(std::ceil(length / 4));
    path.reserve(steps + 1);
    path.push_back({});
    size_t segment = 1;
    for (int step = 1; step <= steps; ++step) {
        double distance = length * step / steps;
        while (segment + 1 < distances.size() && distances[segment] < distance)
            ++segment;
        double start = distances[segment - 1];
        path.push_back(interpolate(vertices[segment - 1], vertices[segment],
                                   (distance - start) / (distances[segment] - start)));
    }
    // Odd spans reverse the tick positions as well as the slider ball.
    spans = repeats;
    spanTime = length / velocity;
    for (int span = 0; span < spans; ++span) {
        size_t first = events.size();
        for (double distance = tickDistance; distance < length - velocity * 10; distance += tickDistance) {
            double fraction = distance / length;
            double elapsed = (span + (span % 2 ? 1 - fraction : fraction)) * spanTime;
            events.push_back({int(std::round(elapsed)), float(fraction)});
        }
        if (span % 2)
            std::reverse(events.begin() + first, events.end());
        events.push_back({int(std::round((span + 1) * spanTime)), float(1 - span % 2), span + 1});
    }
    return duration() > 0;
}

HitSample Slider::edgeSample(HitSample base, int edge) const
{
    if (edge)
        base.filename = 0;
    if (edge < int(edgeSamples.size())) {
        const auto& override = edgeSamples[edge];
        base.flags = override.flags;
        base.normal = override.normal;
        base.addition = override.addition;
    }
    return base;
}

int Slider::duration() const { return events.back().elapsed; }

float Slider::progress(int elapsed) const
{
    if (elapsed >= duration())
        return float(spans % 2);
    double position = std::clamp(elapsed / spanTime, 0.0, double(spans));
    return float(1 - std::abs(std::fmod(position, 2.0) - 1));
}

Point Slider::at(Point origin, float progress) const
{
    float index = std::clamp(progress, 0.f, 1.f) * (path.size() - 1);
    size_t left = std::min(size_t(index), path.size() - 2);
    Point point = interpolate(path[left], path[left + 1], index - left);
    return {origin.horizontal + point.horizontal, origin.vertical + point.vertical};
}

}
