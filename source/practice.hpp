#pragma once

#include <algorithm>
#include <cstdint>

namespace practice {

struct Point {
    float horizontal;
    float vertical;
};

constexpr float scale = 320.f / 512.f;
constexpr float radius = 24.f;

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

enum class Result { None, Hit, Miss };

class Session {
public:
    explicit Session(std::uint32_t seed) : state(seed ? seed : 1) { advance(); }

    Point cursor{256, 192};
    Point target{256, 192};
    unsigned hits = 0;
    unsigned misses = 0;
    bool paused = false;

    Result update(bool touching, int column, int row, bool pressed)
    {
        if (paused)
            return Result::None;
        if (touching)
            cursor = fromTouch(column, row);
        if (!pressed)
            return Result::None;
        if (distanceSquared(cursor, target) > radius * radius) {
            ++misses;
            return Result::Miss;
        }
        ++hits;
        advance();
        return Result::Hit;
    }

private:
    std::uint32_t state;

    unsigned random()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    void advance()
    {
        Point next;
        do {
            next = fromTouch(20 + random() % 280, 20 + random() % 200);
        } while (distanceSquared(next, target) < 96.f * 96.f);
        target = next;
    }
};

}
