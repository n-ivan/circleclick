#pragma once

#include "gameplay/Coordinates.hpp"
#include "graphics/HitArt.hpp"
#include <citro2d.h>

namespace practice {

class HitSkin {
public:
    HitSkin();
    ~HitSkin();
    HitSkin(const HitSkin&) = delete;
    HitSkin& operator=(const HitSkin&) = delete;
    bool ready() const { return texture.data != nullptr; }
    void draw(hit::Layer layer, Point center, float radius, u32 tint);

private:
    C3D_Tex texture{};
};

}
