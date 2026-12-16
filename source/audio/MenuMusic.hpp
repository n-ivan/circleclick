#pragma once

#include <vector>

namespace practice {

struct Beatmap;
struct Menu;

struct MenuStream {
    virtual bool tryStop() = 0;
    virtual void play(const Beatmap& map, bool preview) = 0;
    virtual bool finishedPlaying() const = 0;
protected:
    ~MenuStream() = default;
};

class MenuMusic {
    int song = -1;
    int delay = 0;
    bool preview = false;
    bool active = false;
    bool draining = false;

public:
    void stop(MenuStream& stream);
    void update(Menu& menu, const std::vector<Beatmap>& songs, bool paused, MenuStream& stream);
};

}
