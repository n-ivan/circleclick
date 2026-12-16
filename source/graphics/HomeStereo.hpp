#pragma once

#include <array>

namespace practice::home {

enum Layer { Sky, City, Rail, Blossoms, Wordmark };

struct Plane {
    int left, top, width, height;
};

// Ordered back to front, matching the atlas. Full-width plates overscan both eyes.
inline constexpr std::array<Plane, 4> layers{{
    {-7, 0, 414, 240}, {-5, 76, 410, 152}, {134, 144, 270, 90}, {-3, 0, 92, 211}
}};
inline constexpr float faceDepth = -1.35f;
float disparity(Layer layer, float u, float v);

}
