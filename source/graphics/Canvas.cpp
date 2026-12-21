#include "graphics/Canvas.hpp"
#include <algorithm>
#include <cstring>

namespace practice {

void rounded(float left, float row, float width, float height, float radius, u32 color)
{
    C2D_DrawRectSolid(left + radius, row, 0, width - radius * 2, height, color);
    C2D_DrawRectSolid(left, row + radius, 0, width, height - radius * 2, color);
    for (float column : {left + radius, left + width - radius})
        for (float center : {row + radius, row + height - radius})
            C2D_DrawCircleSolid(column, center, 0, radius, color);
}

void Canvas::text(const char* message, float column, float center, float height, float limit,
          u32 color, bool centered) const
{
    C2D_Text parsed;
    if (font && std::all_of(message, message + std::strlen(message),
        [](unsigned char value) { return value >= 32 && value < 127; }))
        C2D_TextFontParse(&parsed, font, buffer, message);
    else
        C2D_TextParse(&parsed, buffer, message);
    float width, rows;
    C2D_TextGetDimensions(&parsed, 1, 1, &width, &rows);
    if (width <= 0 || rows <= 0)
        return;
    float factor = std::min(height / rows, limit / width);
    C2D_DrawText(&parsed, C2D_WithColor, column - (centered ? width * factor / 2 : 0),
                 center - rows * factor / 2, 0, factor, factor, color);
}

bool Canvas::songBackground(const std::string& path, StereoView view, bool preview, u32 overlay, C2D_Image frame) const
{
    const int width = view.top ? 400 : 320;
    float extra = view.overscan();
    float zoom = 1 + extra / 200;
    auto draw = [&](C2D_Image image, float alpha) {
        if (!image.tex && art)
            image = C2D_SpriteSheetGetImage(art, 1);
        if (!image.tex)
            return false;
        C2D_ImageTint tint;
        C2D_PlainImageTint(&tint, (overlay & 0xffffff) | (u32(255 * alpha) << 24), (overlay >> 24) / 255.f);
        return C2D_DrawImageAt(image, (width - 400) / 2 - extra + view.backgroundShift(),
                               -120 * (zoom - 1), 0, alpha < 1 || overlay ? &tint : nullptr, zoom, zoom);
    };
    if (frame.tex)
        return draw(frame, 1);
    if (preview && backgrounds.opacity() < 1)
        draw(backgrounds.preview(true), 1);
    return draw(preview ? backgrounds.preview(false) : backgrounds.get(path), preview ? backgrounds.opacity() : 1);
}

void Canvas::scene(int index) const
{
    if (art)
        C2D_DrawImageAt(C2D_SpriteSheetGetImage(art, index), 0, 0, 0);
    else
        text("CircleClick", 200, 122, 64, 365, C2D_Color32(248, 10, 100, 255), true);
}

}
