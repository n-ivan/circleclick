#include "graphics/Image.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>

using practice::Image;

int main(int argc, char** argv)
{
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    for (int row = 0; row < Image::height; ++row) {
        for (int column = 0; column < Image::width; ++column) {
            auto index = Image::offset(column, row);
            assert(pixels.at(index) == 0);
            pixels[index] = 1;
        }
    }
    assert(!Image::decode("Makefile", pixels.data()));
    assert(!Image::decode("build/missing.jpg", pixels.data()));
    for (int index = 1; index < argc; ++index) {
        std::fill(pixels.begin(), pixels.end(), 0);
        assert(Image::decode(argv[index], pixels.data()));
        auto filled = std::count_if(pixels.begin(), pixels.end(), [](auto color) { return color != 0; });
        assert(filled > 0);
        std::printf("Decoded %s: %ld nonblack pixels\n", argv[index], long(filled));
    }
}
