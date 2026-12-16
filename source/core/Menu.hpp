#pragma once

#include "beatmap/Beatmap.hpp"

namespace practice {

enum class Page { Home, Library, Settings, Stats, Hidden };
class Profile;
enum class Action { None, Play, Mode, Offset, NoFail, Performance, ToggleMusic, Search, Sort, Filter, Favourite, Reset, Exit };
enum class Button { None, Up, Down, Left, Right, Confirm, Back, Toggle, Previous, Next, Favourite, Filter };
enum class Order { Title, Artist, Difficulty, Recent };
enum class Filter { All, Favourites, Played, Unplayed };

struct SongGroup {
    int first;
    int count;
    int difficulty = 0;
    int catalogIndex = 0;
    unsigned lastPlay = 0;
};

struct Menu {
    static constexpr int musicColumn = 242;
    static constexpr int musicRow = 216;
    static constexpr int musicSpacing = 48;
    static constexpr int settingsTop = 9, settingsStep = 43, settingsCount = 5;
    Page page = Page::Home;
    std::vector<SongGroup> groups;
    Order order = Order::Title;
    Filter filter = Filter::All;
    std::string query;
    int song = 0;
    int focus = 0;
    int age = 0;
    int pulse = 0;
    int direction = 1;
    int circles = 0, sliders = 0, spinners = 0;

    void group(const std::vector<Beatmap>& maps);
    void refresh(const std::vector<Beatmap>& maps, const Profile& profile);
    int track() const { return groups.empty() ? -1 : groups[song].first; }
    void show(Page destination);
    int selected() const;
    int firstRow() const;
    int firstTab() const;
    void move(int delta);
    Action press(Button button);
    Action touch(bool contact, int column, int row);

private:
    std::vector<SongGroup> catalog;
    int remembered = 0;
    void rememberSelection();
    bool touching = false;
    bool dragged = false;
    int startRow = 0;
    int startColumn = 0;
    Action tap(int column, int row);
};

}
