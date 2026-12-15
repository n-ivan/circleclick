#include "gameplay/Practice.hpp"

namespace practice {

Session::Session(std::uint32_t seed) : state(seed ? seed : 1)
{
    advance();
}

Result Session::update(bool touching, int column, int row, bool pressed)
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

unsigned Session::random()
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

void Session::advance()
{
    Point next;
    do {
        next = fromTouch(20 + random() % 280, 20 + random() % 200);
    } while (distanceSquared(next, target) < 96.f * 96.f);
    target = next;
}

}
