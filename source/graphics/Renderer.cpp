#include "graphics/Renderer.hpp"
#include "core/Application.hpp"
#include "input/Keys.hpp"
#include <cstdio>

namespace practice {

namespace {
const u32 ink = C2D_Color32(12, 17, 33, 255);
const u32 panel = C2D_Color32(21, 30, 51, 255);
const u32 mint = C2D_Color32(77, 246, 200, 255);
const u32 coral = C2D_Color32(255, 104, 116, 255);
const u32 white = C2D_Color32(240, 246, 255, 255);
}

Renderer::Renderer(const Application& application)
    : app(application), buffer(C2D_TextBufNew(2048))
{
    menuFont = C2D_FontLoad("romfs:/menu.bcfnt");
    art = C2D_SpriteSheetLoad("romfs:/menu.t3x");
    if (homeScene.ready())
        rightEye = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
}

Renderer::~Renderer()
{
    if (gfxIs3D())
        gfxSet3D(false);
    if (art)
        C2D_SpriteSheetFree(art);
    if (menuFont)
        C2D_FontFree(menuFont);
    if (buffer)
        C2D_TextBufDelete(buffer);
}

bool Renderer::artworkSettled() const
{
    return backgrounds.settled(app.selected.background);
}

void Renderer::draw(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    timing.sample(svcGetSystemTick(), SYSCLOCK_ARM11);
    if ((app.controls.performance || app.debug) && timing.fps > 0)
        std::snprintf(stats, sizeof(stats), "%.1f fps  %.1f avg  %.2f ms  %lu KiB free",
                      timing.fps, timing.averageFps, timing.averageMs,
                      static_cast<unsigned long>(linearSpaceFree() / 1024));
    C2D_TextBufClear(buffer);
    float depth = rightEye && app.menu.page == Page::Home ? osGet3DSliderState() : 0;
    if (gfxIs3D() != (depth > 0))
        gfxSet3D(depth > 0);
    C2D_TargetClear(top, ink);
    C2D_TargetClear(bottom, ink);
    if (app.menu.page != Page::Hidden) {
        C2D_SceneBegin(top);
        menuScreen(true, -depth);
        if (depth > 0) {
            C2D_TargetClear(rightEye, ink);
            C2D_SceneBegin(rightEye);
            menuScreen(true, depth);
        }
        C2D_SceneBegin(bottom);
        menuScreen(false);
        return;
    }
    C2D_SceneBegin(top);
    topScreen();
    C2D_SceneBegin(bottom);
    tablet();
}

void Renderer::label(float center, float row, const char* message, u32 color, float size)
{
    C2D_Text text;
    C2D_TextParse(&text, buffer, message);
    C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, center, row, 0, size, size, color);
}

void Renderer::notes(bool top)
{
    for (int index = std::min(app.chart.next + 15, app.chart.count - 1); index >= app.chart.next; --index) {
        int remaining = app.chart.noteTime(index) - app.chart.time;
        if (remaining > app.chart.rules.preempt)
            continue;
        Point center = screen(app.chart.target(index), top);
        const Note& note = app.selected.notes[index];
        if (note.spinDuration) {
            if (index == app.chart.next)
                spinner(top, remaining, note.spinDuration);
            continue;
        }
        Color combo = app.selected.color(note.color);
        u32 color = C2D_Color32(combo.red, combo.green, combo.blue, 255);
        int number = note.number;
        float size = app.chart.rules.hitRadius * scale;
        if (auto slider = app.chart.slider(index)) {
            sliderBody(*slider, index, top, color, size);
            if (app.chart.tracking.index == index)
                continue;
        }
        float progress = float(std::max(0, remaining)) / app.chart.rules.preempt;
        float ring = size + size * 3 * progress;
        if (remaining > 0)
            approachRing(center, ring, color);
        hitCircle(center, size, color, number, index == app.chart.next);
    }
}

void Renderer::playfield(bool top)
{
    backdrop(top, app.controls.backgroundDim);
    if (top)
        sideMeters();
    judgments(top);
    notes(top);
    cursor(top);
}

const char* Renderer::modeName() const
{
    if (app.controls.mode == Mode::Touch)
        return "Touch";
    return app.controls.mode == Mode::Tablet ? "Tablet" : "Hybrid";
}

void Renderer::topScreen()
{
    C2D_DrawRectSolid(40, 0, 0, 320, 240, panel);
    if (app.music.error()) {
        label(200, 48, "Playback unavailable", mint, .65f);
        label(200, 96, app.audio.available() ? "Check the beatmap audio file" : "DSP unavailable", white);
        label(200, 156, "A   Retry     B   Songs", mint);
        return;
    }
    if (app.chart.finished()) {
        results(true);
        return;
    }
    if (!app.paused && app.controls.mode != Mode::Tablet) {
        dashboard(true);
        return;
    }
    char count[32];
    label(20, 94, "RUN", mint, .38f);
    std::snprintf(count, sizeof(count), "%dx", app.chart.combo);
    label(20, 111, count, white);
    label(380, 94, "ACC", coral, .38f);
    std::snprintf(count, sizeof(count), "%.0f%%", app.chart.accuracy());
    label(380, 111, count, white);
    if (app.paused) {
        label(200, 12, "PAUSED", mint, .7f);
        label(200, 57, "START   Resume     /     A   Restart", white);
        label(200, 84, "B   Main menu", white);
        label(200, 133, "Tap touchscreen for songs", mint);
        char offset[64];
        std::snprintf(offset, sizeof(offset), "L / R   Timing offset: %+d ms", app.controls.offset);
        label(200, 183, offset, mint);
        return;
    }
    playfield(true);
}

void Renderer::tablet()
{
    if (app.chart.finished() && !app.music.error()) {
        results(false);
        return;
    }
    if (app.music.error()) {
        label(160, 104, "A   Retry      B   Songs", mint, .6f);
        return;
    }
    char message[80];
    std::snprintf(message, sizeof(message), "1   %s       /       2   %s",
                  keys[app.controls.buttons[0]].name, keys[app.controls.buttons[1]].name);
    if (app.paused) {
        if (app.binding < 0)
            label(160, 184, "Tap screen for songs", mint, .44f);
        label(160, 12, "Circle Pad or D-pad   Left / Right   Change mode", white, .38f);
        label(160, 35, modeName(), mint, .72f);
        if (app.saveFailed)
            label(160, 205, "Could not save controls to SD", coral, .42f);
        if (app.controls.mode == Mode::Touch) {
            label(160, 103, "Tap targets on the lower screen.", white);
            label(160, 133, "Lift between hits.", white);
            return;
        }
        label(160, 79, message, white, .65f);
        if (app.binding < 0) {
            label(160, 128, "X   Change 1       Y   Change 2", white);
        } else {
            label(160, 128, app.binding ? "Press an unused button for 2" : "Press an unused button for 1", mint);
        }
        label(160, 165, "L / R / D-pad / A / B / X / Y", white, .4f);
        return;
    }
    if (app.controls.mode != Mode::Tablet) {
        playfield(false);
        return;
    }
    dashboard(false);
    cursor(false);
}

}
