#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include <algorithm>
#include <cstring>
#include <string>

namespace practice {

void rounded(float left, float row, float width, float height, float radius, u32 color)
{
    C2D_DrawRectSolid(left + radius, row, 0, width - radius * 2, height, color);
    C2D_DrawRectSolid(left, row + radius, 0, width, height - radius * 2, color);
    for (float column : {left + radius, left + width - radius})
        for (float center : {row + radius, row + height - radius})
            C2D_DrawCircleSolid(column, center, 0, radius, color);
}

C2D_Font Canvas::fontFor(const char* message) const
{
    const bool ascii = std::all_of(message, message + std::strlen(message),
        [](unsigned char value) { return value >= 32 && value < 127; });
    return ascii ? font : nullptr;
}

void Canvas::text(const char* message, float column, float center, float height, float limit,
          u32 color, bool centered) const
{
    C2D_Text parsed;
    C2D_TextFontParse(&parsed, fontFor(message), buffer, message);
    float width, rows;
    C2D_TextGetDimensions(&parsed, 1, 1, &width, &rows);
    if (width <= 0 || rows <= 0)
        return;
    float factor = std::min(height / rows, limit / width);
    C2D_DrawText(&parsed, C2D_WithColor, column - (centered ? width * factor / 2 : 0),
                 center - rows * factor / 2, 0, factor, factor, color);
}

void Canvas::name(const char* message, float column, float center, float height, float limit,
                  u32 color, bool centered) const
{
    constexpr float smallest = .85f;
    const auto face = fontFor(message);
    const auto* info = C2D_FontGetInfo(face);
    // Glyph widths are in font pixels, and text() scales the line height to `height`.
    const float available = limit / (height * smallest) * info->lineFeed;
    auto advance = [&](u32 code) {
        return float(C2D_FontGetCharWidthInfo(face, C2D_FontGlyphIndexFromCodePoint(face, code))->charWidth);
    };
    const float dots = 3 * advance('.');
    float width = 0;
    std::size_t cut = 0;
    const auto* next = reinterpret_cast<const std::uint8_t*>(message);
    while (*next) {
        std::uint32_t code;
        const auto units = decode_utf8(&code, next);
        if (units <= 0)
            break;
        width += advance(code);
        next += units;
        if (width + dots <= available)
            cut = reinterpret_cast<const char*>(next) - message;
        if (width > available) {
            std::string shortened(message, cut);
            while (!shortened.empty() && shortened.back() == ' ')
                shortened.pop_back();
            shortened += "...";
            text(shortened.c_str(), column, center, height, limit, color, centered);
            return;
        }
    }
    text(message, column, center, height, limit, color, centered);
}

void Canvas::prompt(std::initializer_list<const char*> buttons, const char* label, float column, float center,
                    float height, float limit, u32 color, bool centered) const
{
    const float size = height + 1, gap = height * .3f;
    auto iconWidth = [&](const char* button) {
        const auto letters = std::strlen(button);
        return letters > 1 ? height * (.6f + .52f * letters) : *button == 'L' || *button == 'R' ? size * 1.35f : size;
    };
    float icons = 0;
    for (const auto* button : buttons)
        icons += iconWidth(button) + gap;
    C2D_Text parsed;
    C2D_TextFontParse(&parsed, fontFor(label), buffer, label);
    float width = 0, rows = 0;
    C2D_TextGetDimensions(&parsed, 1, 1, &width, &rows);
    const float factor = rows > 0 && width > 0 ? std::min(height / rows, std::max(1.f, limit - icons) / width) : 0;
    float left = column - (centered ? (icons + width * factor) / 2 : 0);
    for (const auto* button : buttons) {
        const float wide = iconWidth(button);
        const bool round = wide == size;
        // Text sits slightly above its centre line, so the icon does too.
        if (round)
            C2D_DrawCircleSolid(left + size / 2, center + 1, 0, size / 2, palette::white);
        else
            rounded(left, center + 1 - size / 2, wide, size, size * .3f, palette::white);
        text(button, left + wide / 2, center, height * (std::strlen(button) > 1 ? .75f : .9f), wide - 3,
             palette::navy, true);
        left += wide + gap;
    }
    if (factor > 0)
        C2D_DrawText(&parsed, C2D_WithColor, left, center - rows * factor / 2, 0, factor, factor, color);
}

void Canvas::confirmation(int row, const char* accept, bool accepting) const
{
    rounded(cancelLeft, row, confirmWidth, confirmHeight, 7, accepting ? palette::slate : palette::accent);
    rounded(acceptLeft, row, confirmWidth, confirmHeight, 7, accepting ? palette::accent : palette::danger);
    text("Cancel", cancelLeft + confirmWidth / 2, row + confirmHeight / 2, 17, confirmWidth - 14, palette::white, true);
    text(accept, acceptLeft + confirmWidth / 2, row + confirmHeight / 2, 17, confirmWidth - 14, palette::white, true);
    prompt({"A"}, "Select", 95, row + 65, 16, 120, palette::cyan, true);
    prompt({"B"}, "Cancel", 225, row + 65, 16, 120, palette::cyan, true);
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
