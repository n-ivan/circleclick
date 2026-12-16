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

void Renderer::sliderTrack(const Slider& path, int index, GameplayView view, u32 color, float size, int stencil, float visibility)
{
    Point origin = app.chart.target(index);
    Point trackOrigin{origin.horizontal + view.trackShift() / scale, origin.vertical};
    auto position = [&](float fraction) { return view.target(path.at(trackOrigin, fraction)); };
    int elapsed = app.chart.time - app.chart.noteTime(index);
    int span = std::clamp(int(std::max(0, elapsed) / path.spanTime), 0, path.spans - 1);
    const auto& stroke = strokes.get(index, path, origin, view.top);
    float shift = view.trackShift();
    auto layer = [&](float radius, u32 shade) {
        shade = modTint(shade, visibility);
        for (int i = 1; i < stroke.count; ++i) {
            Point a = stroke.points[i - 1], b = stroke.points[i];
            if (distanceSquared(a, b) > .01f)
                C2D_DrawLine(a.horizontal + shift, a.vertical, shade, b.horizontal + shift, b.vertical, shade, 2 * radius, 0);
        }
        for (int i = 0; i < stroke.count; ++i)
            skin.draw(hit::Disc, {stroke.points[i].horizontal + shift, stroke.points[i].vertical}, radius, shade);
    };

    // Paint from the inside out once per pixel, including joins and self-crossings.
    // The stencil clears each frame and each of the 16 visible notes gets its own reference.
    C2D_Flush();
    C3D_StencilTest(true, GPU_NOTEQUAL, stencil, 255, 255);
    C3D_StencilOp(GPU_STENCIL_KEEP, GPU_STENCIL_KEEP, GPU_STENCIL_REPLACE);
    C3D_AlphaTest(true, GPU_GREATER, int(55 * visibility));
    float rim = std::clamp(size * .12f, 1.4f, 2.6f);
    u32 highlight = ((color >> 1) & 0x007f7f7f) + 0xff808080;
    layer(size - rim, C2D_Color32(13, 15, 43, 185));
    layer(size - rim * .42f, color);
    layer(size, highlight);
    layer(size + 1.4f, C2D_Color32(8, 9, 32, 176));
    C2D_Flush();
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_StencilTest(false, GPU_ALWAYS, 0, 255, 255);
    C3D_StencilOp(GPU_STENCIL_KEEP, GPU_STENCIL_KEEP, GPU_STENCIL_KEEP);

    auto event = std::lower_bound(path.events.begin(), path.events.end(), elapsed,
                                  [](const SliderEvent& item, int time) { return item.elapsed < time; });
    int limit = int(std::round((span + 1) * path.spanTime));
    color = modTint(color, visibility);
    u32 light = modTint(white, visibility), dark = modTint(ink, visibility);
    for (int shown = 0; event != path.events.end() && event->elapsed < limit && shown < 32; ++event, ++shown) {
        Point tick = position(event->progress);
        float pulse = std::clamp(1 - (event->elapsed - elapsed) / 180.f, 0.f, 1.f);
        skin.draw(hit::Disc, tick, 2.8f + pulse, color);
        skin.draw(hit::Disc, tick, 1.7f + pulse, light);
    }
    bool atEnd = span % 2 == 0;
    Point tip = position(atEnd ? 1.f : 0.f);
    if (span + 1 < path.spans) {
        Point axis = stroke.inward(atEnd);
        float pulse = .1f * std::sin(app.chart.time * .016f);
        skin.draw(hit::Disc, tip, size * .78f, color);
        skin.draw(hit::Disc, tip, size * .68f, dark);
        for (float shift : {-.05f, .32f})
            chevron(tip, axis, size * (shift + pulse), size * .31f, light);
    } else {
        skin.draw(hit::Disc, tip, size * .46f, color);
        skin.draw(hit::Disc, tip, size * .34f, dark);
        skin.draw(hit::Disc, tip, size * .17f, light);
    }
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
    bool following = object && object->following;
    u32 feedback = following ? mint : coral;
    float reach = size * 2.4f;
    skin.draw(hit::Disc, ball, reach, (feedback & 0xffffff) | 0x24000000);
    approachRing(ball, reach, feedback);
    skin.draw(hit::Disc, ball, size * .81f, ink);
    skin.draw(hit::Disc, ball, size * .74f, white);
    skin.draw(hit::Disc, ball, size * .63f, color);
    skin.draw(hit::Gloss, ball, size * .63f, white);
    float angle = elapsed * .014f;
    for (int i = 0; i < 3; ++i)
        skin.draw(hit::Disc, hit::orbit(ball, size * .39f, angle + i * 2.094395f), size * .105f, white);
}

}
