#pragma once

#include "graphics/CacheBudget.hpp"

namespace practice {

enum class Mode { Tablet, Touch, Hybrid };

struct Controls {
    static constexpr unsigned keyCount = 10;
    Mode mode = Mode::Tablet;
    int offset = 0;
    bool noFail = false;
    bool menuMusicPaused = false;
    static constexpr int defaultDim = 70;
    int backgroundDim = defaultDim;
    bool performance = false;
    int musicVolume = 100;
    int hitVolume = 100;
    int cacheMiB = defaultCacheMiB;
    int uiVolume = 100;
    unsigned buttons[2] = {0, 1};

    void cycle(bool forward);
    bool hit(bool touchDown, bool buttonDown) const;
    unsigned activeMods() const;
    bool setMods(unsigned selected);
    bool load(const char* path);
    bool save(const char* path) const;

private:
    unsigned mods = 0;
};

}
