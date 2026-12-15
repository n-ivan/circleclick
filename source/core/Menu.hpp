#pragma once

#include "beatmap/Beatmap.hpp"

namespace practice {

enum class Page { Home, Library, Settings, Stats, Hidden };
enum class Action { None, Play, Practice, Mode, Offset, NoFail, ToggleMusic, Exit };
enum class Button { None, Up, Down, Left, Right, Confirm, Back, Toggle, Practice };

struct SongGroup {
    int first;
    int count;
    int difficulty = 0;
};

struct Menu {
    static constexpr int musicColumn = 294;
    static constexpr int musicRow = 19;
    Page page = Page::Home;
    std::vector<SongGroup> groups;
    int song = 0;
    int focus = 0;
    int age = 0;
    int pulse = 0;
    int direction = 1;
    int circles = 0, sliders = 0, spinners = 0;

    void group(const std::vector<Beatmap>& maps);
    void show(Page destination);
    int selected() const;
    int firstRow() const;
    int firstTab() const;
    Action press(Button button);
    Action touch(bool contact, int column, int row);

private:
    bool touching = false;
    bool dragged = false;
    int startRow = 0;
    int startColumn = 0;
    void move(int delta);
    Action tap(int column, int row);
};

}
