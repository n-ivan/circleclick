#include "graphics/RecordMesh.hpp"
#include <array>
#include <cmath>

namespace practice::record {
namespace detail {

Point polar(float angle, float radiusX, float radiusY, float x = 0, float y = 0, float height = 0)
{
    return vinyl(x + radiusX * std::cos(angle), y + radiusY * std::sin(angle), height);
}

void disc(Mesh& mesh, float x, float y, float radiusX, float radiusY, int steps, Color color)
{
    auto center = mesh.add(vinyl(x, y), color);
    auto first = mesh.add(polar(0, radiusX, radiusY, x, y), color);
    auto previous = first;
    for (int step = 1; step < steps; ++step) {
        auto next = mesh.add(polar(2 * pi * step / steps, radiusX, radiusY, x, y), color);
        mesh.triangle(center, previous, next);
        previous = next;
    }
    mesh.triangle(center, previous, first);
}

void band(Mesh& mesh, float start, float sweep, int steps, float outer, float inner,
                 float outerHeight, float innerHeight, Color color)
{
    auto a = mesh.add(polar(start, outer, outer, 0, 0, outerHeight), color);
    auto b = mesh.add(polar(start, inner, inner, 0, 0, innerHeight), color);
    for (int step = 1; step <= steps; ++step) {
        float angle = start + sweep * step / steps;
        auto c = mesh.add(polar(angle, inner, inner, 0, 0, innerHeight), color);
        auto d = mesh.add(polar(angle, outer, outer, 0, 0, outerHeight), color);
        mesh.quad(a, b, c, d);
        a = d;
        b = c;
    }
}

void groove(Mesh& mesh, float radius, float startDegrees, float endDegrees)
{
    constexpr int steps = 13;
    constexpr float halfWidth = .7f;
    float start = startDegrees * pi / 180;
    float end = endDegrees * pi / 180;
    auto edge = [&](float angle, float side) {
        float x = std::cos(angle);
        float y = std::sin(angle);
        float width = side * halfWidth / std::hypot(tiltRow * x, y);
        return mesh.add(vinyl(x * (radius + width * tiltRow), y * (radius + width / tiltRow)), Color::Ink);
    };
    auto outer = edge(start, 1);
    auto inner = edge(start, -1);
    for (int step = 1; step <= steps; ++step) {
        float angle = start + (end - start) * step / steps;
        auto nextOuter = edge(angle, 1);
        auto nextInner = edge(angle, -1);
        mesh.quad(outer, inner, nextInner, nextOuter);
        outer = nextOuter;
        inner = nextInner;
    }
    for (float angle : {start, end}) {
        disc(mesh, radius * std::cos(angle), radius * std::sin(angle), halfWidth, halfWidth / tiltRow, 10, Color::Ink);
    }
}

Point cubic(const std::array<Point, 4>& curve, float t)
{
    float remaining = 1 - t;
    return curve[0] * (remaining * remaining * remaining) + curve[1] * (3 * remaining * remaining * t) +
           curve[2] * (3 * remaining * t * t) + curve[3] * (t * t * t);
}

void ribbon(Mesh& mesh, const std::array<Point, 4>& upper, const std::array<Point, 4>& lower,
                   Color color)
{
    constexpr int steps = 18;
    auto a = mesh.add(upper.front(), color);
    auto b = a;
    for (int step = 1; step < steps; ++step) {
        float t = float(step) / steps;
        auto c = mesh.add(cubic(lower, t), color);
        auto d = mesh.add(cubic(upper, t), color);
        mesh.triangle(a, c, d);
        if (step > 1)
            mesh.triangle(a, b, c);
        a = d;
        b = c;
    }
    mesh.triangle(a, b, mesh.add(upper.back(), color));
}

void motionMarks(Mesh& mesh)
{
    constexpr Point start{55.14f, 73.1f, 7}, end{88.75f, 56.55f, -17};
    ribbon(mesh, {start, {59.3f, 62.2f, 1}, {79.5f, 55.3f, -12}, end},
           {start, {64.0f, 62.7f, 1}, {80.1f, 57.8f, -12}, end}, Color::White);

    constexpr Point lowerStart{59.7f, 76.1f, 10}, lowerEnd{98.1f, 59.8f, -13};
    ribbon(mesh, {lowerStart, {64.6f, 65.9f, 2}, {85.8f, 58.4f, -8}, lowerEnd},
           {lowerStart, {70.5f, 65.0f, 2}, {85.7f, 60.8f, -8}, lowerEnd}, Color::Cyan);
    constexpr Point highlightEnd{88.5f, 60.8f, -8};
    ribbon(mesh, {lowerStart, {64.8f, 66.0f, 3}, {79.9f, 61.8f, -3}, highlightEnd},
           {lowerStart, {69.6f, 66.2f, 3}, {82.2f, 61.3f, -3}, highlightEnd}, Color::White);
}

void sparkle(Mesh& mesh)
{
    constexpr std::array points{std::array{0.f, -3.4f}, std::array{3.5f, 0.f},
                                std::array{0.f, 3.45f}, std::array{-3.5f, 0.f}};
    Point position = contact();
    auto onFace = [position](float x, float y) {
        return position + Point{x, y, y * tiltDepth / tiltRow};
    };
    auto center = mesh.add(position, Color::Cyan);
    auto first = mesh.add(onFace(points[0][0], points[0][1]), Color::Cyan);
    auto previous = first;
    for (std::size_t arm = 0; arm < points.size(); ++arm) {
        auto a = points[arm];
        auto b = points[(arm + 1) % points.size()];
        for (int step = 1; step <= 5; ++step) {
            float t = step / 5.f;
            float rest = 1 - t;
            float x = a[0] * rest * rest + b[0] * t * t + (a[0] + b[0]) * .24f * t * rest;
            float y = a[1] * rest * rest + b[1] * t * t + (a[1] + b[1]) * .24f * t * rest;
            auto next = arm == points.size() - 1 && step == 5 ? first : mesh.add(onFace(x, y), Color::Cyan);
            mesh.triangle(center, previous, next);
            previous = next;
        }
    }
}

void stylus(Mesh& mesh)
{
    const Point tip = contact();
    const Point shaft = Point{135.5f, 40.43f, 58} - tip;
    float length = std::sqrt(shaft.x * shaft.x + shaft.y * shaft.y + shaft.z * shaft.z);
    float width = std::hypot(shaft.x, shaft.y);
    Point right{-shaft.y / width, shaft.x / width, 0};
    Point front{-shaft.z * right.y / length, shaft.z * right.x / length, width / length};

    constexpr std::array along{0.f, .18f, .81f, .845f, .93f, .975f, 1.f};
    constexpr std::array radius{0.f, 2.7f, 4.0f, 4.0f, 4.0f, 3.0f, 0.f};
    constexpr std::array barrel{Color::Cyan, Color::White, Color::White, Color::Ice,
                                Color::Ink, Color::Teal, Color::Teal, Color::Ink};
    constexpr std::array cap{Color::Ice, Color::White, Color::White, Color::White,
                             Color::Ice, Color::Ice, Color::Ice, Color::Ice};
    // Submit the far facets first so the shared home shader can keep depth writes disabled.
    constexpr std::array order{5, 6, 4, 7, 3, 0, 2, 1};
    auto ringPoint = [&](std::size_t ring, int side) {
        float angle = side * pi / 4;
        return tip + shaft * along[ring] + (right * std::cos(angle) + front * std::sin(angle)) * radius[ring];
    };
    for (int facet : order) {
        for (std::size_t ring = 1; ring < along.size(); ++ring) {
            Color color = ring == 3 ? Color::Ink : ring > 3 ? cap[facet] : barrel[facet];
            auto a = mesh.add(ringPoint(ring - 1, facet), color);
            auto b = mesh.add(ringPoint(ring, facet), color);
            if (ring == along.size() - 1) {
                mesh.triangle(a, b, mesh.add(ringPoint(ring - 1, facet + 1), color));
                continue;
            }
            auto c = mesh.add(ringPoint(ring, facet + 1), color);
            mesh.triangle(a, b, c);
            if (ring > 1)
                mesh.triangle(a, c, mesh.add(ringPoint(ring - 1, facet + 1), color));
        }
    }
}

}

Mesh makeMesh()
{
    Mesh mesh;
    detail::motionMarks(mesh);
    constexpr int rimSteps = 48;
    detail::band(mesh, 0, 2 * pi, rimSteps, 35.6f, 35.6f, -5.55f, -1.1f, Color::Cyan);
    detail::band(mesh, 0, 2 * pi, rimSteps, 35.6f, 34.65f, -1.1f, 0, Color::Ink);
    detail::disc(mesh, 0, 0, 34.65f, 34.65f, rimSteps, Color::Pink);
    detail::disc(mesh, .45f, -4, 11.15f, 11.65f, 32, Color::Cream);
    detail::disc(mesh, .45f, -4.45f, 1.62f, 1.83f, 16, Color::Ink);
    detail::groove(mesh, 27.8f, 204, 262);
    detail::groove(mesh, 21.25f, 190, 252);
    detail::groove(mesh, 27.8f, 5, 72);
    detail::groove(mesh, 21.25f, 1, 86);
    detail::sparkle(mesh);
    detail::stylus(mesh);
    return mesh;
}

}
