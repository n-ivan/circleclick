#include "graphics/Renderer.hpp"
#include "graphics/ModEffects.hpp"
#include "graphics/Palette.hpp"
#include <functional>
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include "gameplay/Mods.hpp"
#include <cstdio>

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
    : app(application), buffer(C2D_TextBufNew(2048)), menuFont(C2D_FontLoad("romfs:/menu.bcfnt")), skin(menuFont)
{
    dots.reserve(hit::StrokeCache::capacity * 16);
    labels.resize(hit::StrokeCache::capacity + std::size(app.chart.recent));
    art = C2D_SpriteSheetLoad("romfs:/menu.t3x");
    manageCache(app.controls.cacheMiB, false);
    // Independent 64 KiB targets let the GPU clear a whole tile without
    // affecting other visible tracks. Uncached tracks use the stencil path.
    tracks.reserve(hit::StrokeCache::capacity);
    for (int i = 0; i < hit::StrokeCache::capacity; ++i) {
        auto& tile = tracks.emplace_back();
        if (!C3D_TexInitVRAM(&tile.texture, hit::TrackBounds::cellWidth, hit::TrackBounds::cellHeight, GPU_RGBA4)) {
            tracks.pop_back();
            break;
        }
        C3D_TexSetFilter(&tile.texture, GPU_LINEAR, GPU_LINEAR);
        tile.target = C3D_RenderTargetCreateFromTex(&tile.texture, GPU_TEXFACE_2D, 0, -1);
        if (!tile.target) {
            C3D_TexDelete(&tile.texture);
            tracks.pop_back();
            break;
        }
    }
}

Renderer::~Renderer()
{
    if (gfxIs3D())
        gfxSet3D(false);
    for (auto& tile : tracks) {
        C3D_RenderTargetDelete(tile.target);
        C3D_TexDelete(&tile.texture);
    }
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

void Renderer::updateSkin()
{
    skinLoader.update(app.skinMenu.active() ? app.skinMenu.focused() : app.controls.skin);
}

bool Renderer::skinSettled() const
{
    return skinLoader.settled(app.controls.skin);
}

void Renderer::applySkin(SkinArt art)
{
    const auto& accent = art.accent;
    palette::accent = accent ? C2D_Color32(accent->red, accent->green, accent->blue, 255) : palette::pink;
    skin.use(std::move(art));
}

bool Renderer::manageCache(int limitMiB, bool clear)
{
    return backgrounds.manageCache(app.songs, limitMiB, clear);
}

void Renderer::draw(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    // FrameBegin has waited for the previous queue; both times now refer
    // to the draw that ran during the interval we just measured.
    timing.sample(svcGetSystemTick(), SYSCLOCK_ARM11, C3D_GetProcessingTime(), C3D_GetDrawingTime());
    if ((app.controls.performance || app.debug) && timing.fps > 0)
        std::snprintf(stats, sizeof(stats), "%.1f fps  %.1f avg  %.2f ms  %lu KiB  U%u",
                      timing.fps, timing.averageFps, timing.averageMs,
                      static_cast<unsigned long>(linearSpaceFree() / 1024), app.music.clock.underruns);
    C2D_TextBufClear(buffer);
    if (auto art = skinLoader.take())
        applySkin(std::move(*art));
    bool counting = app.menu.page == Page::Countdown;
    bool menu = app.menu.page != Page::Hidden && !counting;
    if (menu) {
        strokes.clear();
        for (auto& tile : tracks)
            tile.index = -1;
    }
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

    // Populate the shared screen-plane data and any missing track tiles
    // before binding either eye (or the lower playfield in Touch/Hybrid).
    bool gameplay = !menu && !showingResults && !app.music.error();
    // FrameBegin also releases the last eye's video texture. Select once
    // for both eyes, using song time (not wall time or input calibration).
    const auto& clock = app.music.clock;
    bool animate = (gameplay || app.menu.paused()) && app.controls.backgroundDim < 100 && !clock.underruns;
    movieFrame = video.update(animate ? &app.selected.video : nullptr, app.videoTime(), app.selected.videoStart);
    bool colorOnly = gameplay && tracks.size() == visible.size();
    if (gameplay) {
        prepareNotes(playingTop);
        prepareTracks(playingTop);
        // Stereo is encoded by eye offsets, not Z. Only the uncached
        // stencil fallback needs the depth/stencil attachment in play.
        if (colorOnly) {
            C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
            C3D_AlphaTest(true, GPU_GREATER, 0);
        }
    }
    auto beginScreen = [&](C3D_RenderTarget* target) {
        if (colorOnly) {
            // As in C2D_TargetClear, submit pending work (including any
            // freshly baked tiles) before queuing the screen memory fill.
            C2D_Flush();
            C3D_FrameSplit(0);
            C3D_RenderTargetClear(target, C3D_CLEAR_COLOR, __builtin_bswap32(ink), 0);
        } else {
            C2D_TargetClear(target, ink);
        }
        C2D_SceneBegin(target);
    };
    auto drawEye = [&](C3D_RenderTarget* target, float eye) {
        beginScreen(target);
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
    beginScreen(bottom);
    if (menu)
        menuScreen(false);
    else
        tablet();
    if (counting && !playingTop)
        countdown(false);
    else if (gameplay && !counting)
        gameplayPrompt(false);
    if (colorOnly) {
        C2D_Flush();
        C3D_AlphaTest(false, GPU_ALWAYS, 0);
        C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    }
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

void Renderer::prepareNotes(GameplayView view)
{
    const Chart& chart = app.chart;
    shown = 0;
    dots.clear();
    for (auto& label : labels)
        label.text.buf = nullptr;
    for (const auto& object : chart.active) {
        if (shown == int(visible.size()))
            break;
        visible[shown++] = object.index;
    }
    int first = chart.upcoming(), last = std::min(first + int(visible.size()), chart.count);
    if (!(chart.activeMods & Mod::Hidden))
        prepareDots(view, first, last);
    for (int index = first; index < last && shown < int(visible.size()); ++index) {
        if (chart.noteTime(index) - chart.time > chart.rules.preempt)
            break;
        if (!chart.headJudged(index) && !chart.activeObject(index))
            visible[shown++] = index;
    }
    std::sort(visible.begin(), visible.begin() + shown, std::greater<int>{});
}

u32 Renderer::comboColor(int index) const
{
    // The beatmap's own colours come first, then the skin's.
    const auto& custom = skin.custom().combo;
    const Color combo = app.selected.palette.empty() && !custom.empty() ? custom[index % custom.size()]
                                                                        : app.selected.color(index);
    return C2D_Color32(combo.red, combo.green, combo.blue, 255);
}

int Renderer::notes(GameplayView view)
{
    const Chart& chart = app.chart;
    bool hidden = (chart.activeMods & Mod::Hidden) != 0;
    int first = chart.upcoming();
    for (const auto& dot : dots)
        skin.draw(hit::Disc, dot.center, 2.7f, dot.color);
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
        u32 color = comboColor(note.color);
        float size = chart.rules.hitRadius * scale;
        if (auto slider = chart.slider(index)) {
            float track = hidden ? hiddenTrackOpacity(-remaining, chart.rules.preempt, slider->duration()) : 1;
            sliderBody(*slider, index, view, color, size, slot + 1, track);
            if (chart.headJudged(index))
                continue;
        }
        float progress = float(std::max(0, remaining)) / chart.rules.preempt;
        if (!hidden && remaining > 0)
            noteRing(view.approach(center, progress), size + size * 3 * progress, color);
        float head = hidden ? hiddenHeadOpacity(remaining, chart.rules.preempt) : 1;
        if (head > 0)
            hitCircle(slot, center, size, color, note.number, index == chart.pending, head);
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
    if (app.music.error()) {
        playbackError(true);
        return;
    }
    C2D_DrawRectSolid(40, 0, 0, 320, 240, panel);
    dashboard(true);
}

void Renderer::tablet()
{
    if (app.chart.finished() && !app.music.error()) {
        results(false);
        return;
    }
    if (app.music.error()) {
        playbackError(false);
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
