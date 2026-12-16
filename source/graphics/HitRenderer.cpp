#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/ModEffects.hpp"
#include "core/Application.hpp"
#include <algorithm>
#include <cstdio>

namespace practice {
namespace {
const u32 ink = C2D_Color32(9, 12, 34, 255);
const u32 white = C2D_Color32(255, 255, 255, 255);
const u32 mint = C2D_Color32(87, 255, 208, 255);
const u32 cyan = C2D_Color32(86, 224, 255, 255);
const u32 coral = C2D_Color32(255, 92, 118, 255);
const u32 yellow = C2D_Color32(255, 220, 82, 255);

u32 opacity(u32 color, unsigned alpha)
{
    return (color & 0xffffff) | (alpha << 24);
}
}

void Renderer::approachRing(Point center, float size, u32 color)
{
    float blend = hit::largeRingWeight(size);
    if (blend < 1)
        skin.draw(hit::SmallRing, center, size, opacity(color, (color >> 24) * (1 - blend)));
    if (blend > 0)
        skin.draw(hit::Ring, center, size, opacity(color, (color >> 24) * blend));
}

void Renderer::hitCircle(Point center, float size, u32 color, int number, bool next, float visibility)
{
    float border = std::clamp(size * .09f, 1.f, 2.f);
    skin.draw(hit::Disc, center, size + border, modTint(ink, visibility));
    skin.draw(hit::Disc, center, size, modTint(next ? white : C2D_Color32(197, 205, 234, 255), visibility));
    skin.draw(hit::Disc, center, size - border, modTint(color, visibility));
    skin.draw(hit::Gloss, center, size - border, modTint(white, visibility));
    char digits[12];
    std::snprintf(digits, sizeof(digits), "%d", number);
    Canvas canvas{buffer, menuFont, art, backgrounds};
    float height = size * 1.12f;
    canvas.text(digits, center.horizontal, center.vertical + 1, height, size * 1.35f, modTint(ink, visibility), true);
    canvas.text(digits, center.horizontal, center.vertical, height, size * 1.35f, modTint(white, visibility), true);
}

void Renderer::cursor(bool top)
{
    Point center = screen(app.cursor, top);
    u32 accent = app.flash ? (app.feedback == Grade::Miss ? coral : mint) : yellow;
    if (app.length && distanceSquared(app.cursor, app.trail[app.length - 1]) > 1) {
        for (int i = app.length - 1; i >= 0; --i) {
            Point point = screen(app.trail[i], top);
            float weight = 1 - i / 8.f;
            skin.draw(hit::Disc, point, 1 + 3 * weight, opacity(accent, 155 * weight));
        }
    }
    float radius = 5.5f + app.flash * .3f;
    skin.draw(hit::Glow, center, radius * 3, opacity(accent, 145));
    skin.draw(hit::Disc, center, radius + 1, ink);
    skin.draw(hit::Disc, center, radius, accent);
    skin.draw(hit::Disc, center, radius - 2, ink);
    skin.draw(hit::Disc, center, 1.6f, white);
}

void Renderer::judgments(GameplayView view)
{
    const char* labels[] = {"", "300", "100", "50", "MISS"};
    const u32 colors[] = {white, mint, cyan, yellow, coral};
    Canvas canvas{buffer, menuFont, art, backgrounds};
    float middle = view.top ? 200 : 160;
    for (const auto& judgment : app.chart.recent) {
        int age = app.chart.time - judgment.time;
        if (judgment.grade == Grade::None || age < 0 || age >= 320)
            continue;
        Point point = view.target(judgment.point);
        if (judgment.grade != Grade::Miss)
            point = view.hit(point, age);
        int grade = static_cast<int>(judgment.grade);
        float remaining = hit::burst(age);
        if (remaining > 0 && judgment.grade != Grade::Miss) {
            float size = app.chart.rules.hitRadius * scale * (1.55f - .55f * remaining * remaining);
            approachRing(point, size, opacity(colors[grade], 210 * remaining));
            skin.draw(hit::Glow, point, size, opacity(colors[grade], 180 * remaining));
        }
        float row = std::clamp(point.vertical - 9 - age * .04f, 10.f, 229.f);
        float x = std::clamp(point.horizontal, middle - 134, middle + 134);
        float height = 17 + std::max(0.f, 5 - age * .06f);
        unsigned alpha = std::min(255, (320 - age) * 2);
        canvas.text(labels[grade], x, row + 1, height, 50, opacity(ink, alpha), true);
        canvas.text(labels[grade], x, row, height, 50, opacity(colors[grade], alpha), true);
    }
}

}
