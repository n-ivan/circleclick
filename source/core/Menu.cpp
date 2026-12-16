#include "core/Menu.hpp"
#include <cstdlib>

namespace practice {

void Menu::group(const std::vector<Beatmap>& maps)
{
    groups.clear();
    song = 0;
    circles = sliders = spinners = 0;
    for (int index = 0; index < int(maps.size()); ++index) {
        auto& map = maps[index];
        circles += map.circles;
        sliders += map.sliders;
        spinners += map.spinners;
        if (!index || map.title != maps[index - 1].title || map.artist != maps[index - 1].artist ||
            map.audio != maps[index - 1].audio)
            groups.push_back({index, 1});
        else
            ++groups.back().count;
    }
}

void Menu::show(Page destination)
{
    if (destination == Page::Home)
        focus = page == Page::Settings ? 1 : page == Page::Stats ? 2 : 0;
    else
        focus = 0;
    page = destination;
    touching = false;
    age = pulse = 0;
}

int Menu::selected() const
{
    return groups.empty() ? -1 : groups[song].first + groups[song].difficulty;
}

int Menu::firstRow() const
{
    return std::clamp(song - 1, 0, std::max(0, int(groups.size()) - 3));
}

int Menu::firstTab() const
{
    if (groups.empty())
        return 0;
    const auto& group = groups[song];
    return std::clamp(group.difficulty - 1, 0, std::max(0, group.count - 3));
}

void Menu::move(int delta)
{
    int count = groups.size();
    if (count)
        song = (song + delta + count) % count;
    pulse = 10;
}

Action Menu::press(Button button)
{
    if (button == Button::None)
        return Action::None;
    pulse = 10;
    if (button == Button::Back) {
        if (page == Page::Home)
            focus = 3;
        else
            show(Page::Home);
        return Action::None;
    }
    int step = button == Button::Left || button == Button::Up ? -1 : 1;
    bool horizontal = button == Button::Left || button == Button::Right;
    bool vertical = button == Button::Up || button == Button::Down;
    if (page == Page::Home) {
        if (button == Button::Previous || button == Button::Next)
            move(button == Button::Next ? 1 : -1);
        if (button == Button::Toggle && !groups.empty())
            return Action::ToggleMusic;
        if (vertical) {
            constexpr int up[] = {3, 0, 0, 1};
            constexpr int down[] = {1, 3, 3, 0};
            focus = step < 0 ? up[focus] : down[focus];
        }
        if (horizontal && (focus == 1 || focus == 2))
            focus = step < 0 ? 1 : 2;
        if (button == Button::Confirm) {
            if (focus == 3)
                return Action::Exit;
            show(focus == 0 ? Page::Library : focus == 1 ? Page::Settings : Page::Stats);
        }
    } else if (page == Page::Library) {
        if (button == Button::Toggle)
            return Action::NoFail;
        if (vertical)
            move(step);
        if (button == Button::Confirm)
            return groups.empty() ? Action::None : Action::Play;
        if (horizontal && !groups.empty()) {
            auto& group = groups[song];
            group.difficulty = (group.difficulty + step + group.count) % group.count;
        }
    } else if (page == Page::Settings) {
        if (vertical)
            focus = (focus + step + settingsCount) % settingsCount;
        if (horizontal || button == Button::Confirm) {
            direction = step;
            if (focus == 0) return Action::Mode;
            if (focus == 1) return Action::Offset;
            if (focus == 2) return Action::NoFail;
            if (focus == 3) return Action::Performance;
            if (button == Button::Confirm) show(Page::Home);
        }
    } else if (page == Page::Stats && button == Button::Confirm) {
        show(Page::Home);
    }
    return Action::None;
}

Action Menu::tap(int column, int row)
{
    pulse = 10;
    if (page == Page::Home) {
        if (std::abs(row - musicRow) <= 20) {
            if (std::abs(column - musicColumn) <= 21)
                return press(Button::Toggle);
            if (std::abs(column - musicColumn + musicSpacing) <= 21)
                return press(Button::Previous);
            if (std::abs(column - musicColumn - musicSpacing) <= 21)
                return press(Button::Next);
        }
        if (row >= 38 && row < 121 && column >= 16 && column < 304)
            focus = 0;
        else if (row >= 136 && row < 190 && column >= 14 && column < 306)
            focus = column < 160 ? 1 : 2;
        else if (row >= 200 && column < 100)
            focus = 3;
        else
            return Action::None;
        return press(Button::Confirm);
    }
    if (page == Page::Library) {
        if (row >= 194 && groups.empty())
            return press(Button::Back);
        if (row >= 194)
            return press(column < 130 ? Button::Back : Button::Confirm);
        if (groups.empty())
            return Action::None;
        if (row < 144) {
            int index = firstRow() + row / 48;
            if (index < int(groups.size()))
                song = index;
        } else if (row < 185) {
            auto& group = groups[song];
            int index = firstTab() + column * 3 / 320;
            if (index < group.count)
                group.difficulty = index;
        }
    } else if (page == Page::Settings && row >= settingsTop && row < settingsTop + settingsStep * settingsCount) {
        focus = (row - settingsTop) / settingsStep;
        return press(focus == settingsCount - 1 ? Button::Back : column < 160 ? Button::Left : Button::Right);
    } else if (page == Page::Stats && row >= 180) {
        return press(Button::Back);
    }
    return Action::None;
}

Action Menu::touch(bool contact, int column, int row)
{
    if (contact && !touching) {
        startColumn = column;
        startRow = row;
        dragged = false;
    } else if (contact && page == Page::Library && startRow < 144 && std::abs(row - startRow) >= 32) {
        move(row < startRow ? 1 : -1);
        startRow = row;
        dragged = true;
    } else if (!contact && touching) {
        touching = false;
        if (!dragged)
            return tap(startColumn, startRow);
    }
    touching = contact;
    return Action::None;
}

}
