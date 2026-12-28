#include "graphics/Renderer.hpp"
#include "graphics/ModEffects.hpp"
#include "core/Application.hpp"
#include <cmath>

namespace practice {
namespace {
const u32 ink = C2D_Color32(11, 13, 37, 255);
const u32 white = C2D_Color32(255, 255, 255, 255);
const u32 mint = C2D_Color32(80, 255, 204, 255);
const u32 coral = C2D_Color32(255, 82, 121, 255);

void chevron(Point tip, Point axis, float offset, float radius, u32 color)
{
    Point point{tip.horizontal + offset * axis.horizontal, tip.vertical + offset * axis.vertical};
    for (int side : {-1, 1}) {
        float x = point.horizontal - radius * (axis.horizontal + side * axis.vertical);
        float y = point.vertical - radius * (axis.vertical - side * axis.horizontal);
        C2D_DrawLine(point.horizontal, point.vertical, color, x, y, color, std::max(1.5f, radius * .48f), 0);
    }
}
}

void Renderer::prepareTracks(bool top)
{
    // Pin every surviving tile before claiming space. Long holds can share
    // an index modulo 16 with new sliders, so direct mapping would thrash.
    auto end = visible.begin() + shown;
    for (auto& tile : tracks)
        if (tile.index >= 0 && std::find(visible.begin(), end, tile.index) == end)
            tile.index = -1;

    // Queue the memory fills before submitting any tile draws. Splitting the
    // command list for every tile could exhaust the 32-entry GX queue.
    std::array<TrackTile*, hit::StrokeCache::capacity> dirty;
    int count = 0;
    for (int slot = 0; slot < shown; ++slot) {
        int index = visible[slot];
        if (!app.chart.slider(index) || std::any_of(tracks.begin(), tracks.end(), [index](const TrackTile& t) { return t.index == index; }))
            continue;
        auto tile = std::find_if(tracks.begin(), tracks.end(), [](const TrackTile& t) { return t.index < 0; });
        if (tile == tracks.end())
            break;
        tile->index = index;
        C3D_RenderTargetClear(tile->target, C3D_CLEAR_COLOR, 0, 0);
        dirty[count++] = &*tile;
    }
    if (!count)
        return;

    // Replace instead of blending at joins and self-crossings. The entire
    // texture, including the filtering gutter, starts at transparent black.
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    C3D_AlphaTest(true, GPU_GREATER, 96);
    float size = app.chart.rules.hitRadius * scale;
    for (int i = 0; i < count; ++i) {
        auto& tile = *dirty[i];
        int index = tile.index;
        const auto& stroke = strokes.get(index, *app.chart.slider(index), app.chart.target(index), top);
        auto b = hit::TrackBounds::fit(stroke, size);
        float sx = float(b.texWidth) / b.width, sy = float(b.texHeight) / b.height;
        hit::TrackBounds::Bands bands;
        tile.count = b.split(stroke, size, bands);
        float u = sx / b.cellWidth, v = sy / b.cellHeight;
        for (int j = 0; j < tile.count; ++j) {
            auto p = bands[j];
            tile.parts[j] = {b.left + p.x, b.top + p.y,
                             {u16(p.width), u16(p.height), p.x * u, 1 - p.y * v,
                              (p.x + p.width) * u, 1 - (p.y + p.height) * v}};
        }
        C2D_SceneBegin(tile.target);
        C2D_ViewTranslate(-sx * b.left, -sy * b.top);
        C2D_ViewScale(sx, sy);
        paintTrack(stroke, 0, comboColor(app.selected.notes[index].color), size, 0, 1);
        C2D_Flush();
        C2D_ViewReset();
    }
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
}

void Renderer::paintTrack(const hit::Stroke& stroke, float shift, u32 color, float size, int stencil, float visibility)
{
    auto layer = [&](float radius, u32 shade) {
        shade = modTint(shade, visibility);
        for (int i = 1; i < stroke.count; ++i) {
            Point a = stroke.points[i - 1], b = stroke.points[i];
            if (distanceSquared(a, b) > .01f)
                C2D_DrawLine(a.horizontal + shift + radius * stroke.after[i - 1].horizontal,
                             a.vertical + radius * stroke.after[i - 1].vertical, shade,
                             b.horizontal + shift + radius * stroke.before[i].horizontal,
                             b.vertical + radius * stroke.before[i].vertical, shade, 2 * radius, 0);
        }
        for (int i = 0; i < stroke.capCount; ++i) {
            Point p = stroke.points[stroke.caps[i]];
            skin.draw(hit::Disc, {p.horizontal + shift, p.vertical}, radius, shade);
        }
    };

    float rim = std::clamp(size * .12f, 1.4f, 2.6f);
    u32 highlight = ((color >> 1) & 0x007f7f7f) + 0xff808080;
    u32 body = C2D_Color32(13, 15, 43, 185);
    const auto& custom = skin.custom();
    if (custom.border)
        highlight = C2D_Color32(custom.border->red, custom.border->green, custom.border->blue, 255);
    if (custom.track) {
        // An override replaces the combo colour everywhere on the track, as in osu!.
        color = C2D_Color32(custom.track->red, custom.track->green, custom.track->blue, 255);
        body = (color & 0xffffff) | (185 << 24);
    }
    if (!stencil) {
        // Bake outside-in, overwriting the wider layers with narrower ones.
        layer(size + 1.4f, C2D_Color32(8, 9, 32, 176));
        layer(size, highlight);
        layer(size - rim * .42f, color);
        layer(size - rim, body);
        return;
    }
    // Direct fallback: paint inside-out, blending only once per pixel.
    C2D_Flush();
    C3D_StencilTest(true, GPU_NOTEQUAL, stencil, 255, 255);
    C3D_StencilOp(GPU_STENCIL_KEEP, GPU_STENCIL_KEEP, GPU_STENCIL_REPLACE);
    C3D_AlphaTest(true, GPU_GREATER, int(55 * visibility));
    layer(size - rim, body);
    layer(size - rim * .42f, color);
    layer(size, highlight);
    layer(size + 1.4f, C2D_Color32(8, 9, 32, 176));
    C2D_Flush();
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_StencilTest(false, GPU_ALWAYS, 0, 255, 255);
    C3D_StencilOp(GPU_STENCIL_KEEP, GPU_STENCIL_KEEP, GPU_STENCIL_KEEP);
}

void Renderer::sliderTrack(const Slider& path, int index, GameplayView view, u32 color, float size, int stencil, float visibility)
{
    Point origin = app.chart.target(index);
    Point trackOrigin{origin.horizontal + view.trackShift() / scale, origin.vertical};
    auto position = [&](float fraction) { return view.target(path.at(trackOrigin, fraction)); };
    int elapsed = app.chart.time - app.chart.noteTime(index);
    int span = std::clamp(int(std::max(0, elapsed) / path.spanTime), 0, path.spans - 1);
    auto tile = std::find_if(tracks.begin(), tracks.end(), [index](const TrackTile& t) { return t.index == index; });
    if (tile != tracks.end()) {
        C2D_ImageTint tint;
        C2D_AlphaImageTint(&tint, visibility);
        for (int i = 0; i < tile->count; ++i) {
            const auto& part = tile->parts[i];
            C2D_DrawImageAt({&tile->texture, &part.region}, part.x + view.trackShift(), part.y, 0, &tint);
        }
    } else {
        paintTrack(strokes.get(index, path, origin, view.top), view.trackShift(), color, size, stencil, visibility);
    }

    auto event = std::lower_bound(path.events.begin(), path.events.end(), elapsed,
                                  [](const SliderEvent& item, int time) { return item.elapsed < time; });
    int limit = int(std::round((span + 1) * path.spanTime));
    color = modTint(color, visibility);
    u32 light = modTint(white, visibility), dark = modTint(ink, visibility);
    for (int shown = 0; event != path.events.end() && event->elapsed < limit && shown < 32; ++event, ++shown) {
        Point tick = position(event->progress);
        float pulse = std::clamp(1 - (event->elapsed - elapsed) / 180.f, 0.f, 1.f);
        sliderTick(tick, color, light, size, pulse);
    }
    bool atEnd = span % 2 == 0;
    Point tip = position(atEnd ? 1.f : 0.f);
    if (span + 1 < path.spans) {
        Point axis = strokes.get(index, path, origin, view.top).inward(atEnd);
        float pulse = .1f * std::sin(app.chart.time * .016f);
        reverseMark(tip, axis, color, light, dark, size, pulse);
    } else {
        skin.draw(hit::Disc, tip, size * .46f, color);
        skin.draw(hit::Disc, tip, size * .34f, dark);
        skin.draw(hit::Disc, tip, size * .17f, light);
    }
}

void Renderer::sliderTick(Point tick, u32 color, u32 light, float size, float pulse)
{
    if (skin.has(SkinArt::Tick)) {
        skin.draw(SkinArt::Tick, tick, size * (1 + .25f * pulse), light);
        return;
    }
    skin.draw(hit::Disc, tick, 2.8f + pulse, color);
    skin.draw(hit::Disc, tick, 1.7f + pulse, light);
}

void Renderer::reverseMark(Point tip, Point axis, u32 color, u32 light, u32 dark, float size, float pulse)
{
    skin.draw(hit::Disc, tip, size * .78f, color);
    skin.draw(hit::Disc, tip, size * .68f, dark);
    if (skin.has(SkinArt::Reverse)) {
        // The art points right.
        skin.draw(SkinArt::Reverse, tip, size * (1 + pulse), light, false, std::atan2(axis.vertical, axis.horizontal));
        return;
    }
    for (float shift : {-.05f, .32f})
        chevron(tip, axis, size * (shift + pulse), size * .31f, light);
}

void Renderer::sliderBody(const Slider& path, int index, GameplayView view, u32 color, float size, int stencil, float visibility)
{
    if (visibility > 0)
        sliderTrack(path, index, view, color, size, stencil, visibility);
    int elapsed = app.chart.time - app.chart.noteTime(index);
    if (elapsed < 0)
        return;
    auto object = app.chart.activeObject(index);
    Point ball = view.target(path.at(app.chart.target(index), path.progress(elapsed)));
    sliderBall(ball, color, size, object && object->following, elapsed);
}

void Renderer::sliderBall(Point ball, u32 color, float size, bool following, int elapsed)
{
    u32 feedback = following ? mint : coral;
    float reach = size * 2.4f;
    if (skin.has(SkinArt::Follow)) {
        // Skins show the follow circle only while the ball is held.
        if (following)
            skin.draw(SkinArt::Follow, ball, reach, white);
    } else if (reach >= 44)
        skin.draw(hit::Reach, ball, reach, feedback);
    else {
        skin.draw(hit::Disc, ball, reach, (feedback & 0xffffff) | 0x24000000);
        approachRing(ball, reach, feedback);
    }
    if (skin.has(SkinArt::Ball)) {
        skin.draw(SkinArt::Ball, ball, size, white);
        return;
    }
    skin.draw(hit::Disc, ball, size * .69f, color);
    skin.draw(hit::Ball, ball, size * .81f, white);
    float angle = elapsed * .014f;
    for (int i = 0; i < 3; ++i)
        skin.draw(hit::Disc, hit::orbit(ball, size * .39f, angle + i * 2.094395f), size * .105f, white);
}

}
