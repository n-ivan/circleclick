#pragma once

#include "gameplay/Coordinates.hpp"
#include "graphics/HitArt.hpp"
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
    bool number(int value, Point center, float size, u32 shade, u32 color);

private:
    struct Digit {
        Tex3DS_SubTexture region;
        float offset, advance;
    };
    std::array<Digit, 10> digits{};
    float lineHeight = 0;
    void copyDigits(C2D_Font font);
    C3D_Tex texture{};
};

}
