#include <doctest/doctest.h>
#include "inputs.hpp"
#include "graphics/Image.hpp"
#include "graphics/TextureStore.hpp"
#include <algorithm>
#include <cstdio>
#include <vector>

using practice::Image;

TEST_CASE("Images - texture offsets are unique and within bounds")
{
    CHECK(Image::offset(1, 0) == 1);
    CHECK(Image::offset(0, 1) == 2);
    CHECK(Image::offset(7, 7) == 63);
    CHECK(Image::offset(8, 0) == 64);
    CHECK(Image::offset(0, 8) == 8 * Image::textureWidth);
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
    REQUIRE_FALSE(testFiles.empty());
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    for (auto path : testFiles) {
        CAPTURE(path);
        std::fill(pixels.begin(), pixels.end(), 0x0000);
        REQUIRE(Image::decode(path, pixels.data()));
        const auto first = pixels;
        std::fill(pixels.begin(), pixels.end(), 0xffff);
        REQUIRE(Image::decode(path, pixels.data()));
        bool complete = true;
        for (int row = 0; row < Image::height && complete; ++row) {
            for (int column = 0; column < Image::width && complete; ++column) {
                auto index = Image::offset(column, row);
                complete = pixels[index] == first[index];
            }
        }
        CHECK(complete);
        std::printf("Decoded %s\n", path);
    }
}

TEST_CASE("Images - cancelled requests skip decoding")
{
    std::atomic<bool> cancel{true};
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight, 42);
    CHECK_FALSE(Image::decode("assets/ocean.png", pixels.data(), &cancel));
    CHECK(std::all_of(pixels.begin(), pixels.end(), [](auto value) { return value == 42; }));
}

TEST_CASE("Texture cache - exact round trip, invalidation, cancellation and damaged data")
{
    std::atomic<bool> cancel{false};
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight), restored(pixels.size());
    REQUIRE(Image::decode("assets/ocean.png", pixels.data()));
    const char* source = "build/cache-source.test";
    auto replace = [&](const char* bytes) {
        auto file = std::fopen(source, "wb");
        REQUIRE(file);
        std::fputs(bytes, file);
        std::fclose(file);
    };
    replace("first");
    practice::TextureStore store("build", source);
    REQUIRE(store.write(pixels.data(), cancel));
    REQUIRE(store.read(restored.data(), cancel));
    CHECK(pixels == restored);
    cancel = true;
    std::fill(restored.begin(), restored.end(), 0);
    CHECK_FALSE(store.write(restored.data(), cancel));
    CHECK_FALSE(store.read(restored.data(), cancel));
    cancel = false;
    REQUIRE(store.read(restored.data(), cancel));
    CHECK(pixels == restored);
    replace("other");
    practice::TextureStore changed("build", source);
    CHECK_FALSE(changed.read(restored.data(), cancel));
    REQUIRE(changed.write(pixels.data(), cancel));
    auto file = std::fopen(changed.path().c_str(), "r+b");
    REQUIRE(file);
    REQUIRE(std::fseek(file, -1, SEEK_END) == 0);
    int original = std::fgetc(file);
    REQUIRE(original != EOF);
    REQUIRE(std::fseek(file, -1, SEEK_END) == 0);
    REQUIRE(std::fputc(original ^ 0xff, file) != EOF);
    REQUIRE(std::fclose(file) == 0);
    CHECK_FALSE(changed.read(restored.data(), cancel));
    file = std::fopen(changed.path().c_str(), "wb");
    REQUIRE(file);
    std::fclose(file);
    CHECK_FALSE(changed.read(restored.data(), cancel));
    std::remove(changed.path().c_str());
    std::remove(source);
    CHECK_FALSE(practice::TextureStore("build", source).read(restored.data(), cancel));
}
