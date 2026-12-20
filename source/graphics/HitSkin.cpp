#include "graphics/HitSkin.hpp"
#include "graphics/Image.hpp"
#include <algorithm>
#include <cmath>

namespace practice {
namespace {

constexpr int width = 512, height = 256;

constexpr Tex3DS_SubTexture region(int x, int y, int w, int h)
{
    return {u16(w), u16(h), float(x) / width, 1 - float(y) / height,
            float(x + w) / width, 1 - float(y + h) / height};
}

// Keep the art in the left half and the menu font's digits in the right.
constexpr Tex3DS_SubTexture regions[] = {
    region(0, 0, 128, 128), region(128, 0, 64, 64), region(192, 0, 64, 64),
    region(128, 64, 64, 64), region(192, 64, 64, 64), region(0, 128, 128, 128),
    region(128, 128, 64, 64), region(192, 128, 64, 64), region(128, 192, 64, 64),
};

// Keep one transparent texel for bilinear filtering, but don't rasterize
// the rest of the atlas padding on every disc and approach ring.
constexpr Tex3DS_SubTexture crop(int layer, int inset)
{
    auto tile = regions[layer];
    return region(tile.left * width + inset, (1 - tile.top) * height + inset,
                  tile.width - 2 * inset, tile.height - 2 * inset);
}
constexpr Tex3DS_SubTexture sprites[] = {
    crop(hit::Ring, 5), crop(hit::SmallRing, 1), crop(hit::Disc, 3),
    crop(hit::Gloss, 3), crop(hit::Glow, 3), crop(hit::Reach, 5),
    crop(hit::Head, 3), crop(hit::NextHead, 3), crop(hit::Ball, 3),
};

// A 74x74 square in the middle of the 128px ring is transparent even
// with filtering. Keep all four strips in the same texture batch.
constexpr Tex3DS_SubTexture ringStrips[] = {
    region(5, 5, 118, 22), region(5, 101, 118, 22),
    region(5, 27, 22, 74), region(101, 27, 22, 74),
};

}

HitSkin::HitSkin(C2D_Font font)
{
    if (!C3D_TexInit(&texture, width, height, GPU_RGBA8))
        return;
    C3D_TexSetFilter(&texture, GPU_LINEAR, GPU_LINEAR);
    auto pixels = static_cast<u32*>(texture.data);
    for (int layer = hit::Ring; layer <= hit::Ball; ++layer) {
        const auto& tile = regions[layer];
        int left = tile.left * width, top = (1 - tile.top) * height;
        float half = tile.width / 2;
        for (int y = 0; y < tile.height; ++y) {
            for (int x = 0; x < tile.width; ++x) {
                pixels[Image::offset(left + x, top + y, width)] =
                    hit::pixel(static_cast<hit::Layer>(layer), x + .5f - half, y + .5f - half);
            }
        }
    }
    if (font)
        copyDigits(font);
    C3D_TexFlush(&texture);
}

void HitSkin::copyDigits(C2D_Font font)
{
    // The bundled BCFNT uses tiled A4. Leave other fonts to C2D_DrawText.
    auto info = C2D_FontGetInfo(font);
    auto sheet = info->tglp;
    if (sheet->sheetFmt != GPU_A4 || !sheet->cellHeight || sheet->cellHeight > 62)
        return;
    auto pixels = static_cast<u32*>(texture.data);
    for (int i = 0; i < 10; ++i) {
        fontGlyphPos_s glyph;
        C2D_FontCalcGlyphPos(font, &glyph, C2D_FontGlyphIndexFromCodePoint(font, '0' + i), 0, 1, 1);
        int x0 = std::lround(glyph.texcoord.left * sheet->sheetWidth);
        int y0 = std::lround((1 - glyph.texcoord.top) * sheet->sheetHeight);
        int w = int(glyph.width), h = sheet->cellHeight;
        if (glyph.sheetIndex < 0 || glyph.sheetIndex >= sheet->nSheets || w <= 0 || w > 62 ||
            x0 < 0 || y0 < 0 || x0 + w > sheet->sheetWidth || y0 + h > sheet->sheetHeight)
            return;
        auto src = sheet->sheetData + glyph.sheetIndex * sheet->sheetSize;
        int left = 257 + (i % 4) * 64, top = 1 + (i / 4) * 64;
        digits[i] = {region(left, top, w, h), glyph.xOffset, glyph.xAdvance};
        for (int y = -1; y <= h; ++y) {
            for (int x = -1; x <= w; ++x) {
                u32 alpha = 0;
                if (x >= 0 && y >= 0 && x < w && y < h) {
                    int pos = Image::offset(x0 + x, y0 + y, sheet->sheetWidth);
                    alpha = ((src[pos / 2] >> (4 * (pos & 1))) & 15) * 17;
                }
                pixels[Image::offset(left + x, top + y, width)] = 0xffffff00 | alpha;
            }
        }
    }
    lineHeight = info->lineFeed;
}

bool HitSkin::number(int value, Point center, float size, u32 shade, u32 color)
{
    if (!lineHeight || value < 0)
        return false;
    // Keep the shadow and face in the same batch as rings and heads.
    int sequence[10], n = 0;
    float advance = 0;
    do {
        int digit = value % 10;
        sequence[n++] = digit;
        advance += digits[digit].advance;
        value /= 10;
    } while (value);
    float factor = std::min(size * 1.12f / lineHeight, size * 1.35f / advance);
    for (int pass = 0; pass < 2; ++pass) {
        C2D_ImageTint paint;
        C2D_PlainImageTint(&paint, pass ? color : shade, 1);
        float x = center.horizontal - advance * factor / 2;
        float y = center.vertical - lineHeight * factor / 2 + (1 - pass);
        for (int j = n - 1; j >= 0; --j) {
            const auto& digit = digits[sequence[j]];
            C2D_DrawImageAt({&texture, &digit.region}, x + digit.offset * factor, y, 0, &paint, factor, factor);
            x += digit.advance * factor;
        }
    }
    return true;
}

HitSkin::~HitSkin()
{
    if (ready())
        C3D_TexDelete(&texture);
}

void HitSkin::draw(hit::Layer layer, Point center, float radius, u32 tint)
{
    const auto& sprite = sprites[layer];
    float factor = 2 * radius / (hit::radiusRatio * regions[layer].width);
    float half = factor * sprite.width * .5f;
    C2D_ImageTint paint;
    C2D_PlainImageTint(&paint, tint, layer == hit::Gloss || layer >= hit::Head ? 0.f : 1.f);
    if (layer == hit::Ring && radius >= 50) {
        for (const auto& part : ringStrips) {
            float x = center.horizontal + (part.left * width - 64) * factor;
            float y = center.vertical + (height - part.top * height - 64) * factor;
            C2D_DrawImageAt({&texture, &part}, x, y, 0, &paint, factor, factor);
        }
        return;
    }
    C2D_DrawImageAt({&texture, &sprite}, center.horizontal - half,
                    center.vertical - half, 0, &paint, factor, factor);
}

}
