#pragma once

#include "storage/CacheBudget.hpp"
#include <string>

namespace practice {

enum class Mode { Tablet, Touch, Hybrid };

class PadHit {
public:
    bool update(int x, int y, bool enabled);
    bool held() const { return state == State::Held || state == State::PulledBack; }

private:
    enum class State { Blocked, Ready, Held, PulledBack };
    State state = State::Blocked;
    float extreme = 0;
    int lastX = 0, lastY = 0;
};

struct Controls {
    static constexpr unsigned circlePad = 10, keyCount = circlePad + 1;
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
    std::string skin; // Folder name in Skins. Empty for the built-in look.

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
