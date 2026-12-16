#include <doctest/doctest.h>
#include "inputs.hpp"
#include "graphics/Image.hpp"
#include <algorithm>
#include <cstdio>
#include <vector>

using practice::Image;

TEST_CASE("Images - texture offsets are unique and within bounds")
{
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    for (int row = 0; row < Image::height; ++row) {
        for (int column = 0; column < Image::width; ++column) {
            auto index = Image::offset(column, row);
            REQUIRE(pixels.at(index) == 0);
            pixels[index] = 1;
        }
    }
}

TEST_CASE("Images - invalid and missing files fail to decode")
{
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    CHECK_FALSE(Image::decode("Makefile", pixels.data()));
    CHECK_FALSE(Image::decode("build/missing.jpg", pixels.data()));
}

TEST_CASE("External images - decode supplied artwork")
{
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    for (auto path : testFiles) {
        CAPTURE(path);
        std::fill(pixels.begin(), pixels.end(), 0);
        REQUIRE(Image::decode(path, pixels.data()));
        auto filled = std::count_if(pixels.begin(), pixels.end(), [](auto color) { return color != 0; });
        CHECK(filled > 0);
        std::printf("Decoded %s: %ld nonblack pixels\n", path, long(filled));
    }
}

TEST_CASE("Images - cancelled requests skip decoding")
{
    std::atomic<bool> cancel{true};
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight, 42);
    CHECK_FALSE(Image::decode("assets/ocean.png", pixels.data(), &cancel));
    CHECK(std::all_of(pixels.begin(), pixels.end(), [](auto value) { return value == 42; }));
}
