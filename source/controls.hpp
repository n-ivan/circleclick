#pragma once

#include <cstdio>

namespace practice {

enum class Mode { Tablet, Touch, Hybrid };

struct Controls {
    static constexpr unsigned keyCount = 10;
    Mode mode = Mode::Tablet;
    unsigned buttons[2] = {0, 1};

    void cycle(bool forward)
    {
        mode = static_cast<Mode>((static_cast<unsigned>(mode) + (forward ? 1 : 2)) % 3);
    }

    bool hit(bool touchDown, bool buttonDown) const
    {
        return mode == Mode::Touch ? touchDown : buttonDown;
    }

    bool load(const char* path)
    {
        auto file = std::fopen(path, "r");
        if (!file)
            return false;
        unsigned selected, first, second;
        int fields = std::fscanf(file, "v1 %3u %3u %3u", &selected, &first, &second);
        std::fclose(file);
        if (fields != 3 || selected > 2 || first >= keyCount || second >= keyCount || first == second)
            return false;
        mode = static_cast<Mode>(selected);
        buttons[0] = first;
        buttons[1] = second;
        return true;
    }

    bool save(const char* path) const
    {
        auto file = std::fopen(path, "w");
        if (!file)
            return false;
        int written = std::fprintf(file, "v1 %u %u %u\n", static_cast<unsigned>(mode), buttons[0], buttons[1]);
        return std::fclose(file) == 0 && written > 0;
    }
};

}
