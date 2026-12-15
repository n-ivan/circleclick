#pragma once

#include <cstdint>

namespace practice {

struct Image {
    static constexpr int width = 400;
    static constexpr int height = 240;
    static constexpr int textureWidth = 512;
    static constexpr int textureHeight = 256;

    static bool decode(const char* path, std::uint16_t* pixels);
    static int offset(int column, int row, int stride = textureWidth);
};

}
