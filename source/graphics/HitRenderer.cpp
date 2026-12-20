#include "graphics/Renderer.hpp"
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

void Renderer::hitLabel(int slot, int number, const char* message, Point center, float height, float limit,
                        u32 shade, u32 color)
{
    // The shadow, face and second eye all use the same glyphs this frame.
    auto& label = labels[slot];
    if (!label.text.buf) {
        char digits[12];
        if (!message) {
            std::snprintf(digits, sizeof(digits), "%d", number);
            message = digits;
        }
        C2D_TextFontParse(&label.text, menuFont, buffer, message);
        C2D_TextGetDimensions(&label.text, 1, 1, &label.width, &label.height);
    }
    if (label.width <= 0 || label.height <= 0)
        return;
    float factor = std::min(height / label.height, limit / label.width);
    float x = center.horizontal - label.width * factor / 2;
    float y = center.vertical - label.height * factor / 2;
    C2D_DrawText(&label.text, C2D_WithColor, x, y + 1, 0, factor, factor, shade);
    C2D_DrawText(&label.text, C2D_WithColor, x, y, 0, factor, factor, color);
}

void Renderer::hitCircle(int slot, Point center, float size, u32 color, int number, bool next, float visibility)
{
    float border = std::clamp(size * .09f, 1.f, 2.f);
    if (visibility == 1 && size >= 11 && size <= 23) {
        skin.draw(hit::Disc, center, size - border * .5f, color);
        skin.draw(next ? hit::NextHead : hit::Head, center, size + border, white);
    } else {
        // Preserve Hidden's layered fade and the min/max border widths.
        skin.draw(hit::Disc, center, size + border, modTint(ink, visibility));
        skin.draw(hit::Disc, center, size, modTint(next ? white : C2D_Color32(197, 205, 234, 255), visibility));
        skin.draw(hit::Disc, center, size - border, modTint(color, visibility));
        skin.draw(hit::Gloss, center, size - border, modTint(white, visibility));
    }
    u32 shade = modTint(ink, visibility), face = modTint(white, visibility);
    if (!skin.number(number, center, size, shade, face))
        hitLabel(slot, number, nullptr, center, size * 1.12f, size * 1.35f, shade, face);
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
    const char* grades[] = {"", "300", "100", "50", "MISS"};
    const u32 colors[] = {white, mint, cyan, yellow, coral};
    int slot = hit::StrokeCache::capacity;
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
        hitLabel(slot++, 0, grades[grade], {x, row}, height, 50, opacity(ink, alpha), opacity(colors[grade], alpha));
    }
}

}
