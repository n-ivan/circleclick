#include "core/Menu.hpp"
#include "core/Profile.hpp"
#include <cctype>
#include <strings.h>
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
            groups.push_back({index, 1, 0, int(groups.size())});
        else
            ++groups.back().count;
    }
    catalog = groups;
    remembered = 0;
    reveal(true);
}

void Menu::rememberSelection()
{
    if (!groups.empty())
        remembered = groups[song].catalogIndex;
    for (const auto& group : groups)
        catalog[group.catalogIndex].difficulty = group.difficulty;
}

void Menu::refresh(const std::vector<Beatmap>& maps, const Profile& profile)
{
    rememberSelection();
    groups.clear();
    song = 0;
    auto matches = [&](const std::string& value) {
        return std::search(value.begin(), value.end(), query.begin(), query.end(),
            [](unsigned char left, unsigned char right) { return std::tolower(left) == std::tolower(right); }) != value.end();
    };
    for (auto entry : catalog) {
        const auto& map = maps[entry.first];
        if (filter == Filter::Favourites && !profile.favourite(map.audio))
            continue;
        bool match = query.empty() || matches(map.title) || matches(map.artist);
        for (int tab = 0; tab < entry.count; ++tab) {
            const auto& chart = maps[entry.first + tab];
            entry.lastPlay = std::max(entry.lastPlay, profile.record(chart.path).lastPlay);
            match = match || matches(chart.creator) || matches(chart.version);
        }
        if (!match || (filter == Filter::Played && !entry.lastPlay) || (filter == Filter::Unplayed && entry.lastPlay))
            continue;
        groups.push_back(entry);
    }
    auto precedes = [&](const SongGroup& left, const SongGroup& right) {
        const auto& first = maps[left.first];
        const auto& second = maps[right.first];
        if (order == Order::Recent) return left.lastPlay > right.lastPlay;
        if (order == Order::Difficulty) return first.difficulty < second.difficulty;
        if (order == Order::Artist) return strcasecmp(first.artist.c_str(), second.artist.c_str()) < 0;
        return left.catalogIndex < right.catalogIndex;
    };
    if (order != Order::Title)
        std::stable_sort(groups.begin(), groups.end(), precedes);
    for (size_t index = 0; index < groups.size(); ++index)
        if (groups[index].catalogIndex == remembered)
            song = index;
    reveal(true);
    pulse = 10;
}

void Menu::show(Page destination)
{
    if (destination == Page::Home && (filter != Filter::All || order != Order::Title || !query.empty())) {
        rememberSelection();
        groups = catalog;
        song = remembered;
        query.clear();
        filter = Filter::All;
        order = Order::Title;
    }
    if (destination == Page::Home)
        focus = page == Page::Settings ? 1 : page == Page::Stats ? 2 : 0;
    else
        focus = 0;
    page = destination;
    touching = false;
    age = pulse = focusPulse = 0;
    if (page == Page::Library) {
        reveal(true);
        opening = 10;
    }
}

int Menu::selected() const
{
    return groups.empty() ? -1 : groups[song].first + groups[song].difficulty;
}

int Menu::scrollLimit() const
{
    if (groups.empty())
        return 0;
    int height = int(groups.size()) * LibraryCards::songHeight + groups[song].count * LibraryCards::difficultyHeight;
    return std::max(0, height - (LibraryCards::bottom - LibraryCards::top));
}

void Menu::reveal(bool immediate)
{
    using Cards = LibraryCards;
    targetScroll = 0;
    if (!groups.empty()) {
        const auto& group = groups[song];
        int header = song * Cards::songHeight;
        int bottom = header + Cards::songHeight + (group.difficulty + 1) * Cards::difficultyHeight;
        int context = group.count < 3 ? Cards::songHeight : 0;
        targetScroll = std::clamp(std::max(header - context, bottom - (Cards::bottom - Cards::top)), 0, scrollLimit());
    }
    if (immediate)
        scroll = targetScroll;
}

void Menu::selectSong(int index)
{
    if (index != song && page == Page::Library) {
        if (index > song)
            scroll -= groups[song].count * LibraryCards::difficultyHeight;
        opening = 10;
    }
    song = index;
    reveal(false);
    scroll = std::clamp(scroll, std::max(0, targetScroll - 110), std::min(scrollLimit(), targetScroll + 110));
}

void Menu::tick()
{
    ++age;
    if (pulse)
        --pulse;
    if (focusPulse)
        --focusPulse;
    if (page != Page::Library || touching)
        return;
    if (opening)
        --opening;
    int distance = targetScroll - scroll;
    if (distance)
        scroll += (distance > 0 ? 1 : -1) * ((std::abs(distance) + 3) / 4);
}

LibraryCards Menu::cards() const
{
    LibraryCards visible;
    if (groups.empty())
        return visible;
    using Cards = LibraryCards;
    int offset = scroll;
    int header = (song + 1) * Cards::songHeight;
    int expanded = groups[song].count * Cards::difficultyHeight;
    while (offset < scroll + Cards::bottom - Cards::top) {
        bool detail = offset >= header && offset < header + expanded;
        int height = detail ? Cards::difficultyHeight : Cards::songHeight;
        int index = detail ? song : (offset - (offset >= header ? expanded : 0)) / height;
        if (index >= int(groups.size()))
            break;
        int tab = detail ? (offset - header) / height : -1;
        int start = detail ? header + tab * height : index * height + (index > song ? expanded : 0);
        int left = index == song ? 5 : 19;
        if (detail) {
            int slide = opening ? opening + std::min(tab, 3) : 0;
            left = (tab == groups[song].difficulty ? 18 : 32) + slide * slide / 3;
        }
        visible.rows[visible.count++] = {index, tab, Cards::top + start - scroll, left};
        offset = start + height;
    }
    return visible;
}

void Menu::move(int delta)
{
    int count = groups.size();
    if (count)
        selectSong((song + delta + count) % count);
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
        int previousFocus = focus;
        if (vertical) {
            constexpr int up[] = {3, 0, 0, 1};
            constexpr int down[] = {1, 3, 3, 0};
            focus = step < 0 ? up[focus] : down[focus];
        }
        if (horizontal && (focus == 1 || focus == 2))
            focus = step < 0 ? 1 : 2;
        if (focus != previousFocus)
            focusPulse = 10;
        if (button == Button::Confirm) {
            if (focus == 3)
                return Action::Exit;
            show(focus == 0 ? Page::Library : focus == 1 ? Page::Settings : Page::Stats);
        }
    } else if (page == Page::Library) {
        if (button == Button::Previous) return Action::Search;
        if (button == Button::Next) return Action::Sort;
        if (button == Button::Filter) return Action::Filter;
        if (button == Button::Favourite && !groups.empty()) return Action::Favourite;
        if (button == Button::Toggle)
            return Action::NoFail;
        if (vertical)
            move(step);
        if (button == Button::Confirm)
            return groups.empty() ? Action::None : Action::Play;
        if (horizontal && !groups.empty()) {
            auto& group = groups[song];
            group.difficulty = (group.difficulty + step + group.count) % group.count;
            reveal(false);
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
            if (focus == 4) return Action::Dim;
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
        if (row < 33 && !catalog.empty()) {
            if (column < 80) return Action::Search;
            if (column < 160) return Action::Sort;
            if (column < 240) return Action::Filter;
            return groups.empty() ? Action::Reset : Action::Favourite;
        }
        if (groups.empty() && !catalog.empty() && row >= 100 && row < 160)
            return Action::Reset;
        if (row >= 194 && groups.empty())
            return press(Button::Back);
        if (row >= 194)
            return press(column < 130 ? Button::Back : Button::Confirm);
        if (groups.empty())
            return Action::None;
        if (row >= LibraryCards::bottom)
            return Action::None;
        for (auto card : cards()) {
            int height = card.difficulty < 0 ? LibraryCards::songHeight : LibraryCards::difficultyHeight;
            if (row < card.top || row >= card.top + height - 2 || column < card.left || column >= 315)
                continue;
            if (card.difficulty < 0)
                selectSong(card.group);
            else {
                groups[song].difficulty = card.difficulty;
                reveal(false);
            }
            break;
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
        dragOrigin = scroll;
        dragged = false;
    } else if (contact && page == Page::Library && startRow >= LibraryCards::top &&
               startRow < LibraryCards::bottom && (dragged || std::abs(row - startRow) >= 5)) {
        scroll = targetScroll = std::clamp(dragOrigin + startRow - row, 0, scrollLimit());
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
