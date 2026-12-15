#include "practice.hpp"
#include <cassert>
#include <cstdio>

using namespace practice;

int main()
{
    for (int row = 0; row < 240; ++row) {
        for (int column = 0; column < 320; ++column) {
            Point logical = fromTouch(column, row);
            assert(distanceSquared(screen(logical, true), {column + 40.f, float(row)}) < 0.001f);
            assert(distanceSquared(screen(logical, false), {float(column), float(row)}) < 0.001f);
        }
    }

    Session game(0);
    game.target = {256, 192};
    assert(game.update(true, 176, 120, false) == Result::None);
    assert(game.update(false, 0, 0, true) == Result::Miss);
    assert(game.cursor.horizontal == fromTouch(176, 120).horizontal);
    assert(game.update(true, 175, 120, true) == Result::Hit);
    game.paused = true;
    assert(game.update(true, 0, 0, true) == Result::None);
    assert(game.cursor.horizontal == 280);
    game.paused = false;

    for (int round = 0; round < 1000; ++round) {
        Point previous = game.target;
        Point touch = screen(previous, false);
        assert(touch.horizontal >= 20 && touch.horizontal <= 299);
        assert(touch.vertical >= 20 && touch.vertical <= 219);
        assert(game.update(true, int(touch.horizontal), int(touch.vertical), false) == Result::None);
        assert(game.update(false, 0, 0, true) == Result::Hit);
        assert(distanceSquared(previous, game.target) >= 96.f * 96.f);
    }
    assert(game.hits == 1001 && game.misses == 1);
    std::puts("Passed: 76800 tablet positions, lift, pause, hit boundary, 1000 targets");
}
