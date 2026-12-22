#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include "gameplay/Mods.hpp"
#include "input/Keys.hpp"
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace practice {
namespace {

const u32 navy = C2D_Color32(15, 17, 51, 255);
const u32 track = C2D_Color32(63, 66, 106, 255);
const u32 soft = C2D_Color32(203, 209, 252, 255);
const u32 cyan = C2D_Color32(68, 235, 255, 255);
const u32 pink = C2D_Color32(255, 82, 149, 255);
const u32 white = C2D_Color32(255, 255, 255, 255);

float progress(const Chart& chart)
{
    return std::clamp(float(chart.time) / std::max(1, chart.end), 0.f, 1.f);
}

u32 healthColor(const Chart& chart)
{
    return chart.health <= 25 ? C2D_Color32(255, 92, 91, 255) : C2D_Color32(89, 249, 192, 255);
}

}

void Renderer::backdrop(GameplayView view, int dim)
{
    const int width = view.top ? 400 : 320;
    // Opaque backgrounds can be dimmed by the texture combiner in one pass.
    u32 overlay = C2D_Color32(7, 9, 29, dim * 255 / 100);
    Canvas canvas{buffer, menuFont, art, backgrounds};
    bool playfield = view.top == (app.controls.mode == Mode::Tablet);
    if (dim == 100 || !canvas.songBackground(app.selected.background, view, false, overlay,
                                              playfield ? movieFrame : C2D_Image{}))
        C2D_DrawRectSolid(0, 0, 0, width, 240, overlay);
}

void Renderer::prepareDots(GameplayView view, int first, int last)
{
    const Chart& chart = app.chart;
    for (int index = first; index < last && chart.noteTime(index) - chart.time <= chart.rules.preempt; ++index) {
        auto points = chart.followPoints(index);
        if (!points.count)
            continue;
        float length = std::sqrt(distanceSquared(points.from, points.to));
        float inset = chart.rules.hitRadius / length;
        for (int dot = 1; dot <= points.count; ++dot) {
            float fraction = inset + (1 - 2 * inset) * dot / (points.count + 1);
            int pass = points.start + int((points.end - points.start) * fraction);
            float fadeIn = (chart.time - points.end + chart.rules.preempt) / 160.f;
            float fadeOut = (pass - chart.time) / 180.f;
            int alpha = int(160 * std::clamp(std::min(fadeIn, fadeOut), 0.f, 1.f));
            if (alpha) {
                Point point{points.from.horizontal + (points.to.horizontal - points.from.horizontal) * fraction,
                            points.from.vertical + (points.to.vertical - points.from.vertical) * fraction};
                dots.push_back({view.target(point), C2D_Color32(203, 209, 252, alpha)});
            }
        }
    }
}

void Renderer::gameplayPrompt(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    int center = top ? 200 : 160;
    if (!top && app.seekingIntro()) {
        rounded(72, 94, 176, 44, 12, navy);
        canvas.text("Skipping intro", center, 115, 21, 164, white, true);
        return;
    }
    if (!top && app.introSkipTarget()) {
        rounded(Chart::skipLeft, Chart::skipTop, 320 - Chart::skipLeft, 40, 9, navy);
        canvas.text("Skip intro", 256, 213, 19, 116, white, true);
        canvas.text("SELECT", 256, 230, 13, 116, cyan, true);
    }
    if (top != (app.controls.mode == Mode::Tablet) || !app.music.clock.running)
        return;
    if (int count = app.chart.countdown()) {
        char digit[] = {char('0' + count), 0};
        C2D_DrawCircleSolid(center, 45, 0, 24, navy);
        canvas.text(digit, center, 45, 37, 45, white, true);
    } else if (const auto* period = app.chart.currentBreak()) {
        char line[32];
        int remaining = period->end - app.chart.time;
        std::snprintf(line, sizeof(line), "Break  %ds", (remaining + 999) / 1000);
        rounded(center - 67, 16, 134, 37, 9, navy);
        canvas.text(line, center, 30, 19, 120, white, true);
        float fraction = float(remaining) / (period->end - period->start);
        C2D_DrawRectSolid(center - 54, 43, 0, 108, 3, track);
        C2D_DrawRectSolid(center - 54, 43, 0, 108 * fraction, 3, cyan);
    }
}

void Renderer::sideMeters(float shift)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    auto meter = [&](float x, const char* title, float fraction, u32 color) {
        int fill = int(162 * fraction);
        rounded(x - 14, 14, 28, 212, 12, navy);
        canvas.text(title, x, 29, 13, 23, color, true);
        rounded(x - 3, 42, 6, 168, 3, track);
        C2D_DrawRectSolid(x - 3, 207 - fill, 0, 6, fill, color);
        C2D_DrawCircleSolid(x, 207, 0, 3, color);
        C2D_DrawCircleSolid(x, 207 - fill, 0, 4, white);
    };
    meter(18 + shift, "HP", app.chart.health / 100.f, healthColor(app.chart));
    meter(382 + shift, "TIME", progress(app.chart), cyan);
}

void Renderer::dashboard(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& chart = app.chart;
    backdrop(top, top ? 55 : 76);
    char score[24], accuracy[24], combo[24], line[96];
    std::snprintf(score, sizeof(score), "%08d", chart.score());
    std::snprintf(accuracy, sizeof(accuracy), "%.2f%%", chart.accuracy());
    std::snprintf(combo, sizeof(combo), "%dx", chart.combo);
    if (top) {
        canvas.text(app.selected.title.c_str(), 18, 23, 30, 268);
        canvas.text(app.selected.artist.c_str(), 19, 47, 17, 250, soft);
        rounded(295, 13, 90, 26, 12, pink);
        canvas.text(app.selected.version.c_str(), 340, 25, 17, 80, navy, true);
        rounded(12, 65, 376, 78, 12, navy);
        canvas.text("SCORE", 26, 83, 14, 80, soft);
        canvas.text(score, 24, 112, 44, 180);
        canvas.text("COMBO", 250, 83, 14, 75, soft, true);
        canvas.text(combo, 250, 112, 30, 74, pink, true);
        canvas.text("ACCURACY", 337, 83, 14, 84, soft, true);
        canvas.text(accuracy, 337, 112, 26, 90, cyan, true);
        auto meter = [&](int x, const char* name, float fraction, u32 color) {
            canvas.text(name, x, 161, 15, 122);
            std::snprintf(line, sizeof(line), "%.0f%%", fraction * 100);
            canvas.text(line, x + 150, 161, 16, 42, color, true);
            rounded(x, 175, 172, 6, 3, track);
            C2D_DrawRectSolid(x, 175, 0, 172 * fraction, 6, color);
        };
        meter(18, "HEALTH", chart.health / 100.f, healthColor(chart));
        meter(210, "PROGRESS", progress(chart), cyan);
    } else {
        rounded(6, 6, 308, 49, 10, navy);
        auto metric = [&](int center, const char* label, const char* value, int width, u32 color) {
            canvas.text(label, center, 18, 13, width, soft, true);
            canvas.text(value, center, 37, 24, width, color, true);
        };
        metric(70, "SCORE", score, 116, white);
        metric(169, "COMBO", combo, 70, pink);
        metric(259, "ACCURACY", accuracy, 90, cyan);
        for (int x = 20; x < 320; x += 20)
            for (int y = 70; y <= 190; y += 20)
                C2D_DrawRectSolid(x, y, 0, 2, 2, C2D_Color32(184, 201, 255, 85));
    }
    int center = top ? 200 : 160;
    if (app.benchmark.playing()) {
        int pass = app.benchmark.pass;
        auto format = app.benchmark.report.format(pass);
        char mode[32] = "Static";
        if (pass) std::snprintf(mode, sizeof(mode), "%dx%d / %d fps", format.pixelWidth(), format.pixelHeight(), format.fps);
        std::snprintf(line, sizeof(line), "%d/%d    %s    %ds    B Cancel", pass + 1, app.benchmark.passes(), mode,
                      std::max(0, 31 - app.music.clock.elapsed / 1000));
        rounded(center - 153, 182, 306, 18, 6, navy);
        canvas.text(line, center, 191, 14, 294, cyan, true);
    } else if (chart.activeMods) {
        auto mods = modLabel(chart.activeMods);
        rounded(center - 73, 184, 146, 15, 6, navy);
        canvas.text(mods.c_str(), center, 191, 12, 132, cyan, true);
    }
    C2D_DrawRectSolid(0, 200, 0, center * 2, 40, navy);
    if (app.debug && chart.next > chart.misses())
        std::snprintf(line, sizeof(line), "%+d ms  %s", chart.lastOffset, chart.lastOffset < 0 ? "early" : "late");
    else if (app.controls.performance || app.debug) {
        auto peak = timing.peak();
        std::snprintf(line, sizeof(line), "Peak %.1f ms   CPU %.1f   GPU %.1f",
                      peak.ticks * 1000. / SYSCLOCK_ARM11, peak.cpuMs, peak.gpuMs);
    } else
        std::snprintf(line, sizeof(line), "%s   /   START  Pause     SELECT  Stats", modeName());
    canvas.text(line, center, 211, 15, 304, white, true);
    if (app.controls.mode == Mode::Touch)
        std::snprintf(line, sizeof(line), "Tap targets to hit");
    else
        std::snprintf(line, sizeof(line), "Hit with %s or %s", keys[app.controls.buttons[0]].name,
                      keys[app.controls.buttons[1]].name);
    canvas.text(app.debug || app.controls.performance ? stats : line, center, 229, 15, 304, soft, true);
}

}
