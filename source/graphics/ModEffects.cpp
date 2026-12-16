#include "graphics/Renderer.hpp"
#include "graphics/ModEffects.hpp"
#include "core/Application.hpp"
#include <array>
#include <cmath>

namespace practice {
namespace {
const auto directions = [] {
    std::array<Point, 24> points{};
    for (unsigned i = 0; i < points.size(); ++i) {
        float angle = 6.2831853f * i / points.size();
        points[i] = {std::cos(angle), std::sin(angle)};
    }
    return points;
}();
}

void Renderer::flashlight(GameplayView view)
{
    Point center = view.target(app.cursor);
    center.horizontal = std::clamp(center.horizontal, 0.f, view.top ? 400.f : 320.f);
    center.vertical = std::clamp(center.vertical, 0.f, 240.f);
    float inner = flashlightRadius(app.chart.combo);
    // The outer polygon covers the whole screen even with the cursor at a corner.
    constexpr float feather = 14, outer = 480;
    const u32 clear = C2D_Color32(5, 7, 22, 0);
    const u32 dark = C2D_Color32(5, 7, 22, 255);
    auto at = [&](Point direction, float radius) {
        return Point{center.horizontal + direction.horizontal * radius, center.vertical + direction.vertical * radius};
    };
    auto triangle = [](Point a, u32 colorA, Point b, u32 colorB, Point c, u32 colorC) {
        C2D_DrawTriangle(a.horizontal, a.vertical, colorA, b.horizontal, b.vertical, colorB,
                         c.horizontal, c.vertical, colorC, 0);
    };
    Point previous = directions.back();
    for (Point next : directions) {
        Point a = at(previous, inner), b = at(next, inner);
        Point c = at(previous, inner + feather), d = at(next, inner + feather);
        Point e = at(previous, outer), f = at(next, outer);
        triangle(a, clear, c, dark, b, clear);
        triangle(b, clear, c, dark, d, dark);
        triangle(c, dark, e, dark, d, dark);
        triangle(d, dark, e, dark, f, dark);
        previous = next;
    }
}

}
