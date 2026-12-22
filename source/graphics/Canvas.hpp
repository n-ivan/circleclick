#pragma once

#include "core/ConfirmationLayout.hpp"
#include "graphics/Backgrounds.hpp"
#include "graphics/StereoView.hpp"
#include <initializer_list>

namespace practice {

void rounded(float left, float row, float width, float height, float radius, u32 color);

struct Canvas {
    C2D_TextBuf buffer;
    C2D_Font font;
    C2D_SpriteSheet art;
    Backgrounds& backgrounds;

    void text(const char* message, float column, float center, float height, float limit,
              u32 color = 0xffffffff, bool centered = false) const;
    // For names from beatmaps and players. Shrinks slightly, then cuts the end off with "...".
    void name(const char* message, float column, float center, float height, float limit,
              u32 color = 0xffffffff, bool centered = false) const;
    // Button icons followed by what they do. Round for A, B, X and Y, wide for L, R, START and SELECT.
    void prompt(std::initializer_list<const char*> buttons, const char* label, float column, float center,
                float height, float limit, u32 color = 0xffffffff, bool centered = false) const;
    // Every delete and reset uses this pair. Focus starts on Cancel, and A picks the focused button.
    void confirmation(int row, const char* accept, bool accepting) const;
    static constexpr int cancelLeft = confirmationLayout::cancelLeft, acceptLeft = confirmationLayout::acceptLeft,
                         confirmWidth = confirmationLayout::width, confirmHeight = confirmationLayout::height;
    void scene(int index) const;
    bool songBackground(const std::string& path, StereoView view, bool preview = false, u32 overlay = 0,
                        C2D_Image frame = {}) const;

private:
    C2D_Font fontFor(const char* message) const;
};

}
