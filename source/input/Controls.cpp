#include "input/Controls.hpp"
#include <cstdio>

namespace practice {

void Controls::cycle(bool forward)
{
    mode = static_cast<Mode>((static_cast<unsigned>(mode) + (forward ? 1 : 2)) % 3);
}

bool Controls::hit(bool touchDown, bool buttonDown) const
{
    return mode == Mode::Touch ? touchDown : buttonDown;
}

bool Controls::load(const char* path)
{
    auto file = std::fopen(path, "r");
    if (!file)
        return false;
    unsigned selected, first, second;
    int savedOffset = 0, savedDim = defaultDim, music = 100, hits = 100;
    unsigned savedNoFail = 0, savedPause = 0, savedPerformance = 0;
    int fields = std::fscanf(file, "v1 %3u %3u %3u %4d %1u %1u %1u %4d %4d %4d", &selected, &first, &second,
                             &savedOffset, &savedNoFail, &savedPause, &savedPerformance, &savedDim, &music, &hits);
    std::fclose(file);
    if (fields < 3 || selected > 2 || first >= keyCount || second >= keyCount || first == second)
        return false;
    offset = savedOffset >= -250 && savedOffset <= 250 ? savedOffset : 0;
    noFail = savedNoFail == 1;
    menuMusicPaused = savedPause == 1;
    performance = savedPerformance == 1;
    backgroundDim = savedDim >= 0 && savedDim <= 100 ? savedDim : defaultDim;
    musicVolume = music >= 0 && music <= 100 ? music : 100;
    hitVolume = hits >= 0 && hits <= 100 ? hits : 100;
    mode = static_cast<Mode>(selected);
    buttons[0] = first;
    buttons[1] = second;
    return true;
}

bool Controls::save(const char* path) const
{
    auto file = std::fopen(path, "w");
    if (!file)
        return false;
    int written = std::fprintf(file, "v1 %u %u %u %d %d %d %d %d %d %d\n", static_cast<unsigned>(mode),
                               buttons[0], buttons[1], offset, noFail, menuMusicPaused, performance, backgroundDim,
                               musicVolume, hitVolume);
    return std::fclose(file) == 0 && written > 0;
}

}
