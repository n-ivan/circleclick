#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include "core/Application.hpp"
#include <cmath>
#include <cstdio>

namespace practice {
namespace {

using namespace palette;

// A gentle wave across the lower half of the top screen, in playfield coordinates.
const Slider& sampleSlider()
{
    static const Slider slider = [] {
        Slider wave;
        for (int i = 0; i <= 32; ++i)
            wave.path.push_back({i * 9.5f, 22 * std::sin(i * .19635f)});
        wave.spans = 2;
        return wave;
    }();
    return slider;
}

const char* title(const std::string& name)
{
    return name.empty() ? "Built-in" : name.c_str();
}

}

void Renderer::skinPreview()
{
    constexpr float size = 23;
    const int age = app.menu.age;
    // Preview the skin's colours, not those of whichever beatmap was played last.
    const auto color = [&](int index) {
        const auto& combo = skin.custom().combo;
        const Color value = combo.empty() ? Beatmap{}.color(index) : combo[index % combo.size()];
        return C2D_Color32(value.red, value.green, value.blue, 255);
    };

    const auto& path = sampleSlider();
    constexpr Point origin{76, 214};
    const hit::Stroke stroke(path, origin, true);
    const u32 dark = C2D_Color32(11, 13, 37, 255);
    paintTrack(stroke, 0, color(0), size, 1, 1);
    for (float tick : {.55f, .78f})
        sliderTick(screen(path.at(origin, tick), true), color(0), white, size, 0);
    reverseMark(screen(path.at(origin, 1), true), stroke.inward(true), color(0), white, dark, size, .1f * std::sin(age * .25f));
    hitCircle(hit::StrokeCache::capacity - 1, screen(origin, true), size, color(0), 5, false, 1);
    sliderBall(screen(path.at(origin, .3f), true), color(0), size, true, age * 16);

    for (int i = 3; i >= 0; --i) {
        const Point center{62.f + 92 * i, 62};
        const float progress = 1 - ((age + 68 - 22 * i) % 90) / 90.f;
        noteRing(center, size + size * 1.1f * progress, color(i));
        hitCircle(i, center, size, color(i), i + 1, !i, 1);
    }

    std::array<Point, std::extent_v<decltype(Application::trail)>> trail;
    const auto orbit = [&](int back) { return hit::orbit({346, 150}, 19, (age - back * 2) * .07f); };
    for (int i = 0; i < int(trail.size()); ++i)
        trail[i] = orbit(i + 1);
    drawCursor(orbit(0), trail.data(), trail.size(), C2D_Color32(255, 220, 82, 255), 0);
}

void Renderer::skinScreen(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& menu = app.skinMenu;
    const auto& focused = menu.focused();
    const bool settled = skinLoader.settled(focused);
    if (top) {
        // The colour behind the notes at the default background dim.
        C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(7, 9, 29, 255));
        for (auto& label : labels)
            label.text.buf = nullptr;
        if (settled && skinLoader.missing())
            canvas.text("No images CircleClick can use", 200, 105, 21, 370, alert, true);
        else
            skinPreview();
        C2D_DrawRectSolid(0, 205, 0, 400, 35, navy);
        const auto& name = settled && !skin.custom().name.empty() ? skin.custom().name : focused;
        canvas.name(title(name), 13, 222, 20, 220, white);
        const auto& author = skin.custom().author;
        char line[96];
        std::snprintf(line, sizeof(line), "by %.80s", author.c_str());
        if (!settled)
            canvas.text("Loading...", 310, 222, 16, 160, lilac, true);
        else if (!author.empty() && !focused.empty())
            canvas.name(line, 310, 222, 16, 160, lilac, true);
        return;
    }

    C2D_DrawRectSolid(0, 0, 0, 320, 240, navy);
    canvas.text("Skins", 160, 19, 21, 200, white, true);
    const int count = menu.names.size();
    for (int row = menu.first; row < std::min(count, menu.first + SkinMenu::rows); ++row) {
        const int y = SkinMenu::top + (row - menu.first) * SkinMenu::step, center = y + SkinMenu::height / 2;
        rounded(10, y, 300, SkinMenu::height, 7, row == menu.focus ? accent : slate);
        if (menu.names[row] == app.controls.skin)
            C2D_DrawCircleSolid(24, center, 0, 5, white);
        canvas.name(title(menu.names[row]), 38, center, 18, 262, white);
    }
    if (count > SkinMenu::rows) {
        constexpr float track = SkinMenu::step * SkinMenu::rows;
        const float bar = track * SkinMenu::rows / count;
        C2D_DrawRectSolid(314, SkinMenu::top + (track - bar) * menu.first / (count - SkinMenu::rows), 0, 3, bar, cyan);
    }
    if (count == 1 && !menu.reading) {
        canvas.text("Copy .osk skins to /circleclick/Import, then open", 160, 96, 15, 296, lilac, true);
        canvas.text("Settings > Storage > Import songs and skins.", 160, 116, 15, 296, lilac, true);
    }
    if (menu.message)
        canvas.text(menu.message, 160, 191, 14, 300, cyan, true);
    else if (menu.reading)
        canvas.text("Reading skins...", 160, 191, 14, 300, lilac, true);

    const int center = SkinMenu::footer + SkinMenu::footerHeight / 2;
    rounded(SkinMenu::backLeft, SkinMenu::footer, SkinMenu::backWidth, SkinMenu::footerHeight, 8, slate);
    canvas.prompt({"B"}, "Back", SkinMenu::backLeft + SkinMenu::backWidth / 2, center, 16, SkinMenu::backWidth - 12, white, true);
    if (menu.removable()) {
        rounded(SkinMenu::removeLeft, SkinMenu::footer, SkinMenu::removeWidth, SkinMenu::footerHeight, 8, danger);
        canvas.prompt({"X"}, "Delete", SkinMenu::removeLeft + SkinMenu::removeWidth / 2, center, 16, SkinMenu::removeWidth - 12, white, true);
    }
    rounded(SkinMenu::useLeft, SkinMenu::footer, SkinMenu::useWidth, SkinMenu::footerHeight, 8, accent);
    canvas.prompt({"A"}, "Use", SkinMenu::useLeft + SkinMenu::useWidth / 2, center, 16, SkinMenu::useWidth - 12, white, true);

    if (menu.confirming) {
        C2D_DrawRectSolid(0, 0, 0, 320, 240, C2D_Color32(6, 8, 31, 213));
        rounded(8, 42, 304, 186, 9, navy);
        canvas.text("Delete this skin?", 160, 68, 23, 288, white, true);
        canvas.name(focused.c_str(), 160, 100, 18, 284, cyan, true);
        canvas.text("An .osk file in Import is kept.", 160, 125, 15, 284, lilac, true);
        canvas.confirmation(confirmationLayout::top, "Delete", menu.accepting);
    }
}

}
