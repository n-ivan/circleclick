#pragma once

#include "gameplay/Mods.hpp"
#include <array>

namespace practice {

struct ModChoice {
    Mod mod;
    const char* name;
    const char* description;
};

struct ModsMenu {
    static constexpr std::array<ModChoice, 8> choices{{
        {Mod::NoFail, "No Fail", "Finish the chart even if health reaches zero."},
        {Mod::Autoplay, "Autoplay", "Watch the chart play itself. Scores are unranked."},
        {Mod::Easy, "Easy", "Larger targets and more forgiving timing."},
        {Mod::HardRock, "Hard Rock", "Smaller targets and stricter timing."},
        {Mod::Hidden, "Hidden", "Targets fade before the hit and approach rings disappear."},
        {Mod::Flashlight, "Flashlight", "A spotlight follows the cursor and shrinks as combo rises."},
        {Mod::DoubleTime, "Double Time", "Play the chart at a faster rate."},
        {Mod::HalfTime, "Half Time", "Play the chart at a slower rate."},
    }};
    static constexpr int columns = 2, clear = choices.size(), done = clear + 1, count = done + 1;
    static constexpr int left = 10, top = 38, columnStep = 154, rowStep = 39, width = 146, height = 34;
    static constexpr int libraryRight = 110;

    static constexpr int column(int tile) { return left + (tile % columns) * columnStep; }
    static constexpr int row(int tile) { return top + (tile / columns) * rowStep; }

    static constexpr int tileAt(int x, int y)
    {
        for (int tile = 0; tile < count; ++tile)
            if (x >= column(tile) && x < column(tile) + width && y >= row(tile) && y < row(tile) + height)
                return tile;
        return -1;
    }
};

}
