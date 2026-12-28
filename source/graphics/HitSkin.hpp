#pragma once

#include "gameplay/Coordinates.hpp"
#include "graphics/HitArt.hpp"
#include "graphics/SkinArt.hpp"
#include <citro2d.h>

namespace practice {

class HitSkin {
public:
    explicit HitSkin(C2D_Font font);
    ~HitSkin();
    HitSkin(const HitSkin&) = delete;
    HitSkin& operator=(const HitSkin&) = delete;
    bool ready() const { return texture.data != nullptr; }
    void draw(hit::Layer layer, Point center, float radius, u32 tint);
    // Replaces the player's skin. The GPU must have finished with the previous frame.
    void use(SkinArt art);
    const SkinArt& custom() const { return skin; }
    bool has(SkinArt::Piece piece) const { return skin.has[piece]; }
    // Radius means the same as for the built-in layers. A recoloured piece keeps only its shape.
    void draw(SkinArt::Piece piece, Point center, float radius, u32 tint, bool recolour = false, float angle = 0);
    bool number(int value, Point center, float size, u32 shade, u32 color);

private:
    struct Digit {
        Tex3DS_SubTexture region;
        float offset, advance;
    };
    std::array<Digit, 10> digits{};
    float lineHeight = 0;
    void copyDigits(C2D_Font font);
    SkinArt skin; // Its pixels live in the texture.
    void skinNumber(const int* sequence, int count, Point center, float size, u32 color);
    C3D_Tex texture{};
};

}
