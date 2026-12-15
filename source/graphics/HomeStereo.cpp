#include "graphics/HomeStereo.hpp"
#include <algorithm>

namespace practice::home {

namespace {
float ramp(float value, float start, float end)
{
    return std::clamp((value - start) / (end - start), 0.f, 1.f);
}
}

float disparity(float column, float row)
{
    // One connected mesh owns each wire. Keep its depth constant down each pole.
    float wires = 1.65f + 1.25f * ramp(column, 0, 47) + .85f * ramp(column, 47, 82);
    float sky = 5.6f;
    float coast = 3.25f + 1.65f * ramp(column, 75, 230);
    float horizon = sky + (coast - sky) * ramp(row, std::min(171.f, 116 + .22f * column), 182);
    float scene = wires + (horizon - wires) * ramp(column, 85, 135);
    float train = 1.35f + .55f * ramp(column, 27, 0);
    float silhouette = ramp(row, 110, 120) * ramp(column, 73, 69);
    scene += (train - scene) * silhouette;
    float ground = .9f + 1.25f * ramp(column, 50, 400);
    float start = 185 - 4 * ramp(column, 80, 240);
    return scene + (ground - scene) * ramp(row, start, 213);
}

int letterAlpha(int column, int row, std::uint32_t rgba)
{
    if (row >= 151 || (column >= 160 && row >= 133) || (column >= 240 && row >= 122))
        return 0;
    if (row < 65 || (column < 270 && row < 80) || (column < 197 && row < 94) ||
        (column < 140 && row < std::max(99, 109 - (column - 100) / 3)))
        return 0;
    int red = rgba >> 24;
    int green = (rgba >> 16) & 255;
    if (red > green + 22 || green > red + 44)
        return 0;
    int coverage = std::clamp((green - 34) * 255 / 218, 0, 255);
    return coverage * int(rgba & 255) / 255;
}

}
