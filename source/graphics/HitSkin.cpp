#include "graphics/HitSkin.hpp"
#include "graphics/Image.hpp"

namespace practice {
namespace {

constexpr Tex3DS_SubTexture regions[] = {
    {128, 128, 0, 1, .5f, 0},
    {64, 64, .5f, 1, .75f, .5f},
    {64, 64, .75f, 1, 1, .5f},
    {64, 64, .5f, .5f, .75f, 0},
    {64, 64, .75f, .5f, 1, 0},
};

}

HitSkin::HitSkin()
{
    if (!C3D_TexInit(&texture, 256, 128, GPU_RGBA8))
        return;
    C3D_TexSetFilter(&texture, GPU_LINEAR, GPU_LINEAR);
    auto pixels = static_cast<u32*>(texture.data);
    // The outer eighth of each tile gives filtered edges room to fade.
    for (int layer = hit::Ring; layer <= hit::Glow; ++layer) {
        const auto& region = regions[layer];
        int left = region.left * texture.width;
        int top = (1 - region.top) * texture.height;
        float half = region.width / 2;
        for (int y = 0; y < region.height; ++y) {
            for (int x = 0; x < region.width; ++x) {
                pixels[Image::offset(left + x, top + y, texture.width)] =
                    hit::pixel(static_cast<hit::Layer>(layer), x + .5f - half, y + .5f - half);
            }
        }
    }
    C3D_TexFlush(&texture);
}

HitSkin::~HitSkin()
{
    if (ready())
        C3D_TexDelete(&texture);
}

void HitSkin::draw(hit::Layer layer, Point center, float radius, u32 tint)
{
    const auto& region = regions[layer];
    float half = radius / hit::radiusRatio;
    float factor = 2 * half / region.width;
    C2D_ImageTint paint;
    C2D_PlainImageTint(&paint, tint, layer == hit::Gloss ? 0.f : 1.f);
    C2D_DrawImageAt({&texture, &region}, center.horizontal - half,
                    center.vertical - half, 0, &paint, factor, factor);
}

}
