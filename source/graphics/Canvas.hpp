#pragma once

#include "graphics/Backgrounds.hpp"
#include "graphics/StereoView.hpp"

namespace practice {

void rounded(float left, float row, float width, float height, float radius, u32 color);

struct Canvas {
    C2D_TextBuf buffer;
    C2D_Font font;
    C2D_SpriteSheet art;
    Backgrounds& backgrounds;

    void text(const char* message, float column, float center, float height, float limit,
              u32 color = 0xffffffff, bool centered = false) const;
    void scene(int index) const;
    bool songBackground(const std::string& path, StereoView view, bool preview = false, u32 overlay = 0,
                        C2D_Image frame = {}) const;
};

}
