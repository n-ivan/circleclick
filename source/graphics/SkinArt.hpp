#pragma once

#include "storage/Skins.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace practice {

// A skin converted to the lower half of the gameplay texture. Converting reads the SD card,
// so it runs on a worker. Drawing only copies the result.
struct SkinArt {
    static constexpr int width = 512, height = 256;
    static constexpr int glyphCell = 64;
    // Circle holds the combo-tinted shape. Head and NextHead add its shading and overlay.
    enum Piece { Approach, SmallApproach, Circle, Head, NextHead, Follow, Ball, Reverse, Tick, Cursor, Trail, pieces };
    struct Tile { int left, top, size; };
    static constexpr Tile tiles[pieces] = {
        {0, 0, 128}, {128, 0, 64}, {192, 0, 64}, {128, 64, 64}, {192, 64, 64}, {0, 128, 128},
        {128, 128, 64}, {192, 128, 64}, {128, 192, 64}, {192, 192, 64}, {384, 128, 64},
    };
    // Sizes are in skin pixels, where a hit circle is 128 across.
    struct Glyph { int left, top, columns, rows; float width, height, scale; };

    std::string name, author;
    std::vector<std::uint32_t> pixels;
    std::array<bool, pieces> has{};
    std::array<Glyph, 10> digits{};
    bool numbers = false;
    int overlap = 0;
    // Most approach circles leave this square in the middle of the large tile clear. Its corners
    // must stay inside the ring. Skipping it saves a lot of blending while circles overlap.
    static constexpr int holeStart = 32, holeSize = 64;
    bool hollowApproach = false;
    // The skin's own size for the cursor and trail, as half the width of a tile.
    float cursorSpan = 0, trailSpan = 0;
    std::vector<Color> combo;
    std::optional<Color> border, track, accent;

    bool load(const std::string& folder, const std::atomic<bool>* cancel = nullptr);
    std::uint32_t pixel(Piece piece, int x, int y) const;
    bool any() const;
};

}
