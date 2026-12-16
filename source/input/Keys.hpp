#pragma once

#include "input/Controls.hpp"
#include <3ds.h>

namespace practice {

struct Key {
    u32 mask;
    const char* name;
};

inline constexpr Key keys[] = {
    {KEY_L, "L"}, {KEY_DRIGHT, "Right"}, {KEY_R, "R"}, {KEY_DLEFT, "Left"},
    {KEY_DUP, "Up"}, {KEY_DDOWN, "Down"}, {KEY_A, "A"}, {KEY_B, "B"},
    {KEY_X, "X"}, {KEY_Y, "Y"}, {0, "Circle Pad"}
};

static_assert(sizeof(keys) / sizeof(keys[0]) == Controls::keyCount);

}
