#pragma once

#include <algorithm>

namespace practice {

struct Point {
    float horizontal;
    float vertical;
};

constexpr Point playfieldCenter{256, 192};
constexpr float scale = 320.f / 512.f;

constexpr Point fromTouch(int column, int row)
{
    return {std::clamp(column, 0, 319) / scale, std::clamp(row, 0, 239) / scale};
}

constexpr Point screen(Point point, bool top)
{
    return {point.horizontal * scale + (top ? 40.f : 0.f), point.vertical * scale};
}

constexpr float distanceSquared(Point first, Point second)
{
    float horizontal = first.horizontal - second.horizontal;
    float vertical = first.vertical - second.vertical;
    return horizontal * horizontal + vertical * vertical;
}

}
