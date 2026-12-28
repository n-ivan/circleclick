#include "input/Controls.hpp"
#include "gameplay/Mods.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace practice {

bool PadHit::update(int x, int y, bool enabled)
{
    constexpr int release = 55, press = 62;
    constexpr int pullback = 31, repush = 24;
    int radiusSquared = x * x + y * y;
    if (radiusSquared <= release * release) {
        state = State::Ready;
        return false;
    }
    if (!enabled)
        state = State::Blocked;
    if (state == State::Blocked)
        return false;

    // A fast reversal can cross the release zone entirely between samples.
    // Check the chord's distance from centre, ignoring turns around the rim.
    if (held() && lastX * x + lastY * y < 0) {
        int dx = x - lastX, dy = y - lastY;
        long long cross = lastX * y - lastY * x;
        if (cross * cross <= 1LL * release * release * (dx * dx + dy * dy))
            state = State::Ready;
    }
    lastX = x;
    lastY = y;
    // Track peak and trough across frames. A partial pullback rearms the
    // next flick without breaking a slider or spinner hold.
    float radius = std::sqrt(float(radiusSquared));
    if (state == State::Held) {
        extreme = std::max(extreme, radius);
        if (extreme - radius >= pullback) {
            state = State::PulledBack;
            extreme = radius;
        }
        return false;
    }
    if (state == State::PulledBack) {
        extreme = std::min(extreme, radius);
        if (radius - extreme < repush)
            return false;
    }
    if (radius < press)
        return false;
    state = State::Held;
    extreme = radius;
    return true;
}

void Controls::cycle(bool forward)
{
    mode = static_cast<Mode>((static_cast<unsigned>(mode) + (forward ? 1 : 2)) % 3);
}

bool Controls::hit(bool touchDown, bool buttonDown) const
{
    return mode == Mode::Touch ? touchDown : buttonDown;
}

unsigned Controls::activeMods() const
{
    return mods | (noFail ? unsigned(Mod::NoFail) : 0);
}

bool Controls::setMods(unsigned selected)
{
    if (!validMods(selected))
        return false;
    noFail = (selected & Mod::NoFail) != 0;
    mods = selected & ~Mod::NoFail;
    return true;
}

bool Controls::load(const char* path)
{
    auto file = std::fopen(path, "r");
    if (!file)
        return false;
    unsigned selected, first, second;
    int savedOffset = 0, savedDim = defaultDim, music = 100, hits = 100, ui = 100;
    unsigned savedNoFail = 0, savedPause = 0, savedPerformance = 0;
    char cache[16]{}, mask[16]{};
    int fields = std::fscanf(file, "v1 %3u %3u %3u %4d %1u %1u %1u %4d %4d %4d %15s %4d", &selected, &first, &second,
                             &savedOffset, &savedNoFail, &savedPause, &savedPerformance, &savedDim, &music, &hits, cache, &ui);
    if (fields == 12)
        std::fscanf(file, "%*[ \t]%15[^ \t\r\n]", mask);
    // Versions before skins read one line and ignore the rest.
    std::string savedSkin;
    char line[1024];
    while (std::fgets(line, sizeof(line), file))
        if (!std::strncmp(line, "skin ", 5))
            savedSkin.assign(line + 5, std::strcspn(line + 5, "\r\n"));
    std::fclose(file);
    if (fields < 3 || selected > 2 || first >= keyCount || second >= keyCount || first == second)
        return false;
    offset = savedOffset >= -250 && savedOffset <= 250 ? savedOffset : 0;
    const bool plainName = savedSkin.compare(0, 1, ".") != 0 && savedSkin.find_first_of("/\\:") == savedSkin.npos;
    skin = plainName ? savedSkin : std::string{};
    noFail = savedNoFail == 1;
    mods = 0;
    menuMusicPaused = savedPause == 1;
    performance = savedPerformance == 1;
    backgroundDim = savedDim >= 0 && savedDim <= 100 ? savedDim : defaultDim;
    musicVolume = music >= 0 && music <= 100 ? music : 100;
    hitVolume = hits >= 0 && hits <= 100 ? hits : 100;
    char* end;
    long limit = std::strtol(cache, &end, 10);
    cacheMiB = end != cache && !*end && end < cache + sizeof(cache) - 1 &&
               limit >= 0 && limit <= 256 && validCacheMiB(int(limit)) ? int(limit) : defaultCacheMiB;
    uiVolume = ui >= 0 && ui <= 100 ? ui : 100;
    unsigned long savedMods = std::strtoul(mask, &end, 10);
    if (mask[0] >= '0' && mask[0] <= '9' && !*end && end < mask + sizeof(mask) - 1 &&
        savedMods <= 255 && !(savedMods & Mod::NoFail))
        setMods(activeMods() | unsigned(savedMods));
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
    int written = std::fprintf(file, "v1 %u %u %u %d %d %d %d %d %d %d %d %d %u\n", static_cast<unsigned>(mode),
                               buttons[0], buttons[1], offset, noFail, menuMusicPaused, performance, backgroundDim,
                               musicVolume, hitVolume, validCacheMiB(cacheMiB) ? cacheMiB : defaultCacheMiB, uiVolume, mods);
    if (!skin.empty() && std::fprintf(file, "skin %s\n", skin.c_str()) < 0)
        written = -1;
    return std::fclose(file) == 0 && written > 0;
}

}
