#include "graphics/Renderer.hpp"
#include "graphics/ModEffects.hpp"
#include <functional>
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include "gameplay/Mods.hpp"
#include <cstdio>
#include <functional>

namespace practice {

namespace {
const u32 ink = C2D_Color32(12, 17, 33, 255);
const u32 panel = C2D_Color32(21, 30, 51, 255);
const u32 mint = C2D_Color32(77, 246, 200, 255);
const u32 white = C2D_Color32(240, 246, 255, 255);
}

C3D_RenderTarget* gameplayTarget(gfxScreen_t screen, gfx3dSide_t side)
{
    auto target = C3D_RenderTargetCreate(240, screen == GFX_TOP ? 400 : 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (target)
        C3D_RenderTargetSetOutput(target, screen, side, GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
    return target;
}

Renderer::Renderer(const Application& application)
    : app(application), buffer(C2D_TextBufNew(2048))
{
    menuFont = C2D_FontLoad("romfs:/menu.bcfnt");
    art = C2D_SpriteSheetLoad("romfs:/menu.t3x");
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

bool Renderer::manageCache(int limitMiB, bool clear)
{
    return backgrounds.manageCache(app.songs, limitMiB, clear);
}

bool Renderer::splash(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    if (!homeScene.ready() || !C3D_FrameBegin(C3D_FRAME_SYNCDRAW))
        return false;
    const u32 black = C2D_Color32(0, 0, 0, 255);
    C2D_TargetClear(bottom, black);
    C2D_SceneBegin(bottom);
    C2D_TargetClear(top, black);
    C2D_SceneBegin(top);
    homeScene.drawLogo();
    C3D_FrameEnd(0);
    return true;
}

void Renderer::draw(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    timing.sample(svcGetSystemTick(), SYSCLOCK_ARM11);
    if ((app.controls.performance || app.debug) && timing.fps > 0)
        std::snprintf(stats, sizeof(stats), "%.1f fps  %.1f avg  %.2f ms  %lu KiB  U%u",
                      timing.fps, timing.averageFps, timing.averageMs,
                      static_cast<unsigned long>(linearSpaceFree() / 1024), app.music.clock.underruns);
    C2D_TextBufClear(buffer);
    bool counting = app.menu.page == Page::Countdown;
    bool menu = app.menu.page != Page::Hidden && !counting;
    if (menu)
        strokes.clear();
    bool playingTop = !menu && app.controls.mode == Mode::Tablet
                      && !app.music.error() && !app.chart.finished();
    bool showingResults = !menu && !app.music.error() && app.chart.finished();
    bool songInfo = app.menu.page == Page::Library && !app.menu.groups.empty();
    bool stereo = playingTop || showingResults ||
                  (menu && app.menu.page != Page::Storage &&
                   (app.menu.paused() || songInfo || homeScene.ready()));
    float depth = stereo ? stereoDepth(osGet3DSliderState()) : 0;
    if (depth > 0 && !triedStereo) {
        triedStereo = true;
        rightEye = gameplayTarget(GFX_TOP, GFX_RIGHT);
    }
    if (!rightEye)
        depth = 0;
    if (gfxIs3D() != (depth > 0))
        gfxSet3D(depth > 0);

    auto drawEye = [&](C3D_RenderTarget* target, float eye) {
        C2D_TargetClear(target, ink);
        C2D_SceneBegin(target);
        if (menu)
            menuScreen(true, eye);
        else if (playingTop)
            playfield({true, eye});
        else if (showingResults)
            results({true, eye});
        else
            topScreen();
        if (counting && playingTop)
            countdown(true);
        else if (playingTop)
            gameplayPrompt(true);
        batteryIndicator(playingTop);
    };
    drawEye(top, -depth);
    if (depth > 0)
        drawEye(rightEye, depth);
    C2D_TargetClear(bottom, ink);
    C2D_SceneBegin(bottom);
    if (menu)
        menuScreen(false);
    else
        tablet();
    if (counting && !playingTop)
        countdown(false);
    else if (!menu && !counting && !showingResults && !app.music.error())
        gameplayPrompt(false);
}

void Renderer::batteryIndicator(bool playfield)
{
    auto warning = app.batteryWarning();
    if (warning == BatteryWarning::None)
        return;

    bool critical = warning == BatteryWarning::Critical;
    u32 color = critical ? C2D_Color32(255, 130, 139, 255) : C2D_Color32(255, 212, 122, 255);
    if (!playfield) {
        rounded(277, 2, 119, 17, 5, ink);
        Canvas{buffer, menuFont, art, backgrounds}.text(
            critical ? "Battery critical" : "Battery low", 321, 10, 14, 80, color, true);
    }
    C2D_DrawRectSolid(373, 5, 0, 16, 9, color);
    C2D_DrawRectSolid(389, 8, 0, 2, 3, color);
    C2D_DrawRectSolid(374, 6, 0, 14, 7, ink);
    C2D_DrawRectSolid(375, 7, 0, critical ? 2 : 5, 5, color);
}

void Renderer::label(float center, float row, const char* message, u32 color, float size)
{
    C2D_Text text;
    C2D_TextParse(&text, buffer, message);
    C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, center, row, 0, size, size, color);
}

int Renderer::notes(GameplayView view)
{
    const Chart& chart = app.chart;
    bool hidden = (chart.activeMods & Mod::Hidden) != 0;
    std::array<int, hit::StrokeCache::capacity> visible;
    int shown = 0;
    for (const auto& object : chart.active) {
        if (shown == int(visible.size()))
            break;
        visible[shown++] = object.index;
    }
    int first = chart.upcoming(), last = std::min(first + int(visible.size()), chart.count);
    if (!hidden)
        followPoints(view, first, last);
    for (int index = first; index < last && shown < int(visible.size()); ++index) {
        if (chart.noteTime(index) - chart.time > chart.rules.preempt)
            break;
        if (!chart.headJudged(index) && !chart.activeObject(index))
            visible[shown++] = index;
    }
    std::sort(visible.begin(), visible.begin() + shown, std::greater<int>{});
    int visibleSpinner = -1;
    for (int slot = 0; slot < shown; ++slot) {
        int index = visible[slot];
        int remaining = chart.noteTime(index) - chart.time;
        Point center = view.target(chart.target(index));
        const Note& note = app.selected.notes[index];
        if (note.spinDuration) {
            auto object = chart.activeObject(index);
            if (object || index == first) {
                visibleSpinner = index;
                spinner(view, remaining, object ? &object->spinner : nullptr, hidden);
            }
            continue;
        }
        Color combo = app.selected.color(note.color);
        u32 color = C2D_Color32(combo.red, combo.green, combo.blue, 255);
        float size = chart.rules.hitRadius * scale;
        if (auto slider = chart.slider(index)) {
            float track = hidden ? hiddenTrackOpacity(-remaining, chart.rules.preempt, slider->duration()) : 1;
            sliderBody(*slider, index, view, color, size, slot + 1, track);
            if (chart.headJudged(index))
                continue;
        }
        float progress = float(std::max(0, remaining)) / chart.rules.preempt;
        if (!hidden && remaining > 0)
            approachRing(view.approach(center, progress), size + size * 3 * progress, color);
        float head = hidden ? hiddenHeadOpacity(remaining, chart.rules.preempt) : 1;
        if (head > 0)
            hitCircle(center, size, color, note.number, index == chart.pending, head);
    }
    return visibleSpinner;
}

void Renderer::playfield(GameplayView view)
{
    backdrop(view, app.controls.backgroundDim);
    judgments(view);
    int spinnerIndex = notes(view);
    if (app.chart.activeMods & Mod::Flashlight)
        flashlight(view);
    if (view.top)
        sideMeters(view.hudShift());
    if (spinnerIndex >= 0) {
        const auto& chart = app.chart;
        auto object = chart.activeObject(spinnerIndex);
        spinnerHud(view, chart.noteTime(spinnerIndex) - chart.time, app.selected.notes[spinnerIndex].spinDuration,
                   object ? &object->spinner : nullptr);
    }
    cursor(view.top);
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
    dashboard(true);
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
    if (app.controls.mode != Mode::Tablet) {
        playfield(false);
        return;
    }
    dashboard(false);
    cursor(false);
}

}
