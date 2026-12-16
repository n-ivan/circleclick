#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include <array>
#include <cstdio>

namespace practice {
namespace {
constexpr float turn = 6.2831853f;
const u32 navy = C2D_Color32(13, 15, 44, 255);
const u32 track = C2D_Color32(59, 61, 105, 255);
const u32 white = C2D_Color32(255, 255, 255, 255);
const u32 cyan = C2D_Color32(69, 231, 255, 255);
const u32 mint = C2D_Color32(84, 255, 185, 255);
const u32 pink = C2D_Color32(255, 87, 151, 255);

const auto markers = [] {
    std::array<Point, 48> points{};
    for (unsigned i = 0; i < points.size(); ++i)
        points[i] = hit::orbit({}, 77, (float(i) / points.size() - .25f) * turn);
    return points;
}();
}

void Renderer::spinner(GameplayView view, int remaining, const Spinner* spin, bool hidden)
{
    Point center = view.target(Spinner::center);
    Canvas canvas{buffer, menuFont, art, backgrounds};
    bool active = spin != nullptr;
    bool clear = active && spin->turns >= spin->required;
    u32 color = clear ? mint : active && spin->tracking ? cyan : pink;
    float angle = active ? spin->angle() : -turn / 4;
    float progress = active ? spin->progress() : 0;
    skin.draw(hit::Disc, center, 88, C2D_Color32(8, 11, 35, 224));
    approachRing(center, 86, color);
    for (unsigned i = 0; i < markers.size(); ++i) {
        Point point{center.horizontal + markers[i].horizontal, center.vertical + markers[i].vertical};
        bool lit = i + 1 <= markers.size() * progress;
        skin.draw(hit::Disc, point, lit ? 3.8f : 2.6f, lit ? color : track);
    }
    skin.draw(hit::Disc, center, 67, navy);
    for (float radius : {47.f, 54.f, 61.f})
        approachRing(center, radius, track);
    for (int i = 0; i < 3; ++i) {
        Point point = hit::orbit(center, 54, angle + i * turn / 3);
        skin.draw(hit::Disc, point, i ? 4 : 9, i ? color : white);
        if (!i)
            skin.draw(hit::Disc, point, 6, color);
    }
    skin.draw(hit::Disc, center, 40, color);
    skin.draw(hit::Disc, center, 37, navy);
    char text[32];
    if (active) {
        std::snprintf(text, sizeof(text), "%d / %d", spin->turns, spin->required);
        canvas.text(text, center.horizontal, 109, 24, 60, white, true);
        if (spin->bonus())
            std::snprintf(text, sizeof(text), "+%d", spin->bonus());
        else
            std::snprintf(text, sizeof(text), "%s", clear ? "CLEAR" : "SPIN");
        canvas.text(text, center.horizontal, 132, 17, 58, color, true);
    } else {
        float progress = float(remaining) / app.chart.rules.preempt;
        if (!hidden)
            approachRing(view.approach(center, progress), 86 + 32 * progress, white);
        canvas.text("SPIN", center.horizontal, 120, 24, 60, white, true);
    }
}

void Renderer::spinnerHud(GameplayView view, int remaining, int duration, const Spinner* spin)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    float fraction = std::clamp(1 + float(remaining) / duration, 0.f, 1.f);
    float center = view.target(Spinner::center).horizontal + view.hudShift();
    u32 color = spin && spin->turns >= spin->required ? mint : spin && spin->tracking ? cyan : pink;
    rounded(center - 74, 10, 148, 9, 4, navy);
    C2D_DrawRectSolid(center - 70, 13, 0, 140 * fraction, 3, color);
    rounded(center - 100, 215, 200, 21, 9, navy);
    canvas.text(app.controls.mode == Mode::Touch ? "Trace circles with the stylus" : "Hold a hit button and spin",
                center, 225, 16, 186, white, true);
}

}
