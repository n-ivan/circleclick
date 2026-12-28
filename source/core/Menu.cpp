#include "core/Menu.hpp"
#include "core/ConfirmationLayout.hpp"
#include "core/ModsMenu.hpp"
#include "storage/Profile.hpp"
#include <cctype>
#include <cstdlib>

namespace practice {

void Menu::group(const std::vector<Beatmap>& maps)
{
    groups.clear();
    expanded = -1;
    onDifficulty = false;
    tapFrames = 0;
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
    int openCatalog = expanded < 0 ? -1 : groups[expanded].catalogIndex;
    rememberSelection();
    groups.clear();
    expanded = -1;
    tapFrames = 0;
    song = 0;
    auto matches = [&](const std::string& value) {
        return std::search(value.begin(), value.end(), query.begin(), query.end(),
            [](unsigned char left, unsigned char right) { return std::tolower(left) == std::tolower(right); }) != value.end();
    };
    const auto* collection = profile.collection(collectionFilter);
    if (!collection)
        collectionFilter.clear();
    for (auto entry : catalog) {
        const auto& map = maps[entry.first];
        if (collection && !std::binary_search(collection->songs.begin(), collection->songs.end(), map.audio))
            continue;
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
    for (size_t index = 0; index < groups.size(); ++index) {
        if (groups[index].catalogIndex == remembered)
            song = index;
        if (groups[index].catalogIndex == openCatalog)
            expanded = index;
    }
    onDifficulty = onDifficulty && expanded == song;
    reveal(true);
    pulse = 10;
}

void Menu::toggleFavourite(const std::vector<Beatmap>& maps, Profile& profile)
{
    if (groups.empty())
        return;
    int place = song;
    int current = groups[song].catalogIndex;
    profile.toggleFavourite(maps[groups[song].first].audio);
    refresh(maps, profile);
    // A song that left the Favourites list hands its place to the next one.
    if (!groups.empty() && groups[song].catalogIndex != current) {
        song = std::min(place, int(groups.size()) - 1);
        onDifficulty = false;
        reveal(true);
    }
}

void Menu::openFilters()
{
    if (catalog.empty())
        return;
    choosingFilter = true;
    filterRow = int(filter);
    touching = false;
    tapFrames = 0;
}

Action Menu::filterPress(Button button)
{
    if (button == Button::Up || button == Button::Down) {
        filterRow = (filterRow + (button == Button::Up ? filterRows() - 1 : 1)) % filterRows();
    } else if (button == Button::Back || button == Button::Filter) {
        choosingFilter = false;
        touching = false;
    } else if (button == Button::Confirm) {
        choosingFilter = false;
        touching = false;
        if (filterRow == 4)
            collectionFilter.clear();
        else
            filter = static_cast<Filter>(filterRow);
        return Action::Filter;
    }
    return Action::None;
}

Action Menu::setting(int row) const
{
    static constexpr Action items[tabs][5] = {
        {Action::Mode, Action::BindFirst, Action::BindSecond},
        {Action::MusicVolume, Action::HitVolume, Action::UiVolume, Action::Offset, Action::Calibrate},
        {Action::NoFail, Action::Dim, Action::Performance, Action::ChooseSkin}
    };
    // The preview needs the top screen, which shows the paused song.
    if (items[tab][row] == Action::ChooseSkin && settingsOrigin != Page::Home)
        return Action::None;
    return items[tab][row];
}

int Menu::settingCount() const
{
    int count = 0;
    while (count < 5 && setting(count) != Action::None)
        ++count;
    return count;
}

bool Menu::adjustable() const
{
    if (page != Page::Settings || focus >= settingCount())
        return false;
    auto action = setting(focus);
    return action == Action::Dim || action == Action::Offset ||
           action == Action::MusicVolume || action == Action::HitVolume || action == Action::UiVolume;
}

bool Menu::paused() const
{
    return page == Page::Pause || page == Page::Countdown ||
           (page == Page::Settings && settingsOrigin == Page::Pause);
}

void Menu::startResume(std::uint64_t nowMs)
{
    show(Page::Countdown);
    resumeStart = nowMs;
    seconds = 3;
}

bool Menu::updateResume(std::uint64_t nowMs)
{
    if (page != Page::Countdown)
        return false;
    auto elapsed = nowMs - resumeStart;
    if (elapsed < 3000) {
        seconds = 3 - int(elapsed / 1000);
        return false;
    }
    seconds = 0;
    show(Page::Hidden);
    return true;
}

void Menu::show(Page destination)
{
    if (destination == Page::Storage && (page != Page::Settings || settingsOrigin != Page::Home))
        return;
    if (destination == Page::Settings && page != Page::Storage) {
        tab = 0;
        settingsOrigin = page == Page::Pause ? Page::Pause : Page::Home;
    }
    if (destination == Page::Home && (filter != Filter::All || !query.empty() || !collectionFilter.empty())) {
        rememberSelection();
        groups = catalog;
        song = remembered;
        query.clear();
        collectionFilter.clear();
        filter = Filter::All;
    }
    if (destination == Page::Home)
        focus = page == Page::Settings || page == Page::Storage ? 1 : page == Page::Stats ? 2 : 0;
    else
        focus = destination == Page::Pause && page == Page::Settings ? 2 : 0;
    if (destination == Page::Home) {
        expanded = -1;
        onDifficulty = false;
    }
    tapFrames = 0;
    choosingFilter = false;
    bool returningFromMods = page == Page::Mods;
    page = destination;
    if (progression()) {
        progressionTab = progressionRow = progressionCount = 0;
        progressionConfirmation = Action::None;
    }
    touching = false;
    age = pulse = focusPulse = 0;
    if (page == Page::Library && !returningFromMods)
        reveal(true);
}

void Menu::leaveStorage(int next)
{
    show(next < 0 ? Page::Home : Page::Settings);
    if (next >= 0)
        tab = next;
}

int Menu::selected() const
{
    return groups.empty() ? -1 : groups[song].first + groups[song].difficulty;
}

int Menu::expandedHeight() const
{
    return expanded < 0 ? 0 : groups[expanded].count * LibraryCards::difficultyHeight;
}

int Menu::scrollLimit() const
{
    int height = int(groups.size()) * LibraryCards::songHeight + expandedHeight();
    return std::max(0, height - (LibraryCards::bottom - LibraryCards::top));
}

void Menu::reveal(bool immediate)
{
    using Cards = LibraryCards;
    constexpr int viewport = Cards::bottom - Cards::top;
    int start = song * Cards::songHeight + (song > expanded ? expandedHeight() : 0);
    int height = Cards::songHeight;
    if (onDifficulty) {
        start += height + groups[song].difficulty * Cards::difficultyHeight;
        height = Cards::difficultyHeight;
    } else if (song == expanded) {
        height = std::min(viewport, height + expandedHeight());
    }
    targetScroll = std::clamp(std::clamp(scroll, start + height - viewport, start), 0, scrollLimit());
    scroll = immediate ? targetScroll : std::clamp(scroll, std::max(0, targetScroll - 110),
                                                    std::min(scrollLimit(), targetScroll + 110));
}

void Menu::toggleSong(int index)
{
    if (index > expanded)
        scroll -= expandedHeight();
    expanded = expanded == index ? -1 : index;
    song = index;
    onDifficulty = false;
    opening = expanded < 0 ? 0 : 10;
    reveal(false);
}

void Menu::stepRow(int step)
{
    if (groups.empty())
        return;
    auto& group = groups[song];
    if (onDifficulty && step < 0 && group.difficulty == 0) {
        onDifficulty = false;
    } else if (onDifficulty && group.difficulty + step < group.count) {
        group.difficulty += step;
    } else if (!onDifficulty && step > 0 && song == expanded) {
        onDifficulty = true;
        group.difficulty = 0;
    } else {
        move(step);
        onDifficulty = step < 0 && song == expanded;
        if (onDifficulty)
            groups[song].difficulty = groups[song].count - 1;
    }
    reveal(false);
}

void Menu::tick()
{
    ++age;
    if (tapFrames)
        --tapFrames;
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
    int header = (expanded + 1) * Cards::songHeight;
    int extra = expandedHeight();
    while (offset < scroll + Cards::bottom - Cards::top) {
        bool detail = offset >= header && offset < header + extra;
        int height = detail ? Cards::difficultyHeight : Cards::songHeight;
        int index = detail ? expanded : (offset - (offset >= header ? extra : 0)) / height;
        if (index >= int(groups.size()))
            break;
        int tab = detail ? (offset - header) / height : -1;
        int start = detail ? header + tab * height : index * height + (index > expanded ? extra : 0);
        int left = index == song ? 5 : 19;
        if (detail) {
            int slide = opening ? opening + std::min(tab, 3) : 0;
            left = (onDifficulty && index == song && tab == groups[song].difficulty ? 18 : 32) + slide * slide / 3;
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
        song = (song + delta + count) % count;
    pulse = 10;
}

Action Menu::press(Button button)
{
    if (button == Button::None)
        return Action::None;
    tapFrames = 0;
    pulse = 10;
    if (page == Page::Mods) {
        touching = false;
        if (button == Button::Back || button == Button::Toggle || (button == Button::Confirm && focus == ModsMenu::done))
            show(Page::Library);
        else if (button == Button::Up)
            focus = (focus + ModsMenu::count - ModsMenu::columns) % ModsMenu::count;
        else if (button == Button::Down)
            focus = (focus + ModsMenu::columns) % ModsMenu::count;
        else if (button == Button::Left || button == Button::Right)
            focus ^= 1;
        else if (button == Button::Confirm)
            return focus == ModsMenu::clear ? Action::ClearMods : Action::ToggleMod;
        return Action::None;
    }
    if (progression()) {
        touching = false;
        return progressionPress(button);
    }
    if (choosingFilter)
        return filterPress(button);
    if (button == Button::Back) {
        if (page == Page::Pause)
            return Action::Resume;
        if (page != Page::Home)
            show(page == Page::Settings ? settingsOrigin : Page::Home);
        return Action::None;
    }
    int step = button == Button::Left || button == Button::Up ? -1 : 1;
    bool horizontal = button == Button::Left || button == Button::Right;
    bool vertical = button == Button::Up || button == Button::Down;
    if (page == Page::Pause) {
        if (vertical)
            focus = (focus + step + pauseCount) % pauseCount;
        if (button == Button::Confirm) {
            if (focus == 0) return Action::Resume;
            if (focus == 1) return Action::Restart;
            if (focus == 2) show(Page::Settings);
            else return Action::Songs;
        }
    } else if (page == Page::Home) {
        if (button == Button::Previous || button == Button::Next)
            move(button == Button::Next ? 1 : -1);
        if (button == Button::Favourite)
            return Action::SwitchPlayer;
        if (button == Button::Toggle && !groups.empty())
            return Action::ToggleMusic;
        int previousFocus = focus;
        if (vertical)
            focus = focus == 0 ? 1 : 0;
        if (horizontal && (focus == 1 || focus == 2))
            focus = step < 0 ? 1 : 2;
        if (focus != previousFocus)
            focusPulse = 10;
        if (button == Button::Confirm)
            show(focus == 0 ? Page::Library : focus == 1 ? Page::Settings : Page::Stats);
    } else if (page == Page::Library) {
        if (button == Button::Previous) return catalog.empty() ? Action::None : Action::Search;
        if (button == Button::Filter) openFilters();
        if (button == Button::Next && !groups.empty()) return Action::ToggleFavourite;
        if (button == Button::Confirm && groups.empty() && !catalog.empty()) return Action::Reset;
        if (button == Button::Toggle) {
            show(Page::Mods);
            return Action::None;
        }
        if (button == Button::Favourite) {
            show(Page::Records);
            if (groups.empty())
                switchProgressionTab(Collections);
        }
        if (vertical)
            stepRow(step);
        if (button == Button::Confirm && !groups.empty()) {
            if (onDifficulty)
                return Action::Play;
            toggleSong(song);
        }
    } else if (page == Page::Settings) {
        if (button == Button::Previous || button == Button::Next) {
            int next = (tab + (button == Button::Next ? 1 : -1) + visibleTabs()) % visibleTabs();
            if (next == tabs)
                return Action::OpenStorage;
            tab = next;
            focus = 0;
        }
        int back = settingCount();
        if (vertical)
            focus = (std::min(focus, back) + step + back + 1) % (back + 1);
        if (horizontal || button == Button::Confirm) {
            direction = step;
            sliderValue = -1;
            if (focus >= back) {
                if (horizontal && showExit())
                    focus = back + (button == Button::Right);
                if (button == Button::Confirm) {
                    if (showExit() && focus > back)
                        return Action::Exit;
                    show(settingsOrigin);
                }
            } else if (button == Button::Confirm || adjustable() || setting(focus) == Action::Mode) {
                return setting(focus);
            }
        }
    }
    return Action::None;
}

void Menu::progressionRows(int count)
{
    progressionCount = count;
    progressionRow = std::clamp(progressionRow, 0, std::max(0, count - 1));
}

void Menu::openCollection(int index)
{
    show(Page::Collection);
    openedCollection = index;
}

void Menu::returnToCollections()
{
    show(Page::Records);
    progressionTab = Collections;
    progressionRow = openedCollection + 2;
}

void Menu::switchProgressionTab(int next)
{
    if (progressionTab == next)
        return;
    progressionTab = next;
    progressionRow = 0;
}

Action Menu::progressionPress(Button button)
{
    if (progressionConfirmation != Action::None) {
        if (button == Button::Left || button == Button::Right)
            progressionAccepting = button == Button::Right;
        if (button != Button::Back && button != Button::Confirm)
            return Action::None;
        Action confirmed = progressionConfirmation;
        progressionConfirmation = Action::None;
        return button == Button::Confirm && progressionAccepting ? confirmed : Action::None;
    }
    if (button == Button::Back) {
        if (page == Page::Collection)
            returnToCollections();
        else
            show(page == Page::Stats ? Page::Home : Page::Library);
        return Action::None;
    }
    if (page != Page::Collection && (button == Button::Previous || button == Button::Next)) {
        int count = progressionTabs();
        switchProgressionTab((progressionTab + (button == Button::Next ? 1 : count - 1)) % count);
        return Action::None;
    }
    if (page == Page::Records && progressionTab == Collections && button == Button::Favourite)
        return Action::NewCollection;
    if (button == Button::Up || button == Button::Down) {
        progressionRow += button == Button::Up ? -1 : 1;
        progressionRows(progressionCount);
    } else if (button == Button::Left && progressionFirst() > 0) {
        progressionRow = progressionFirst() - progressionPageSize;
    } else if (button == Button::Right && progressionFirst() + progressionPageSize < progressionCount) {
        progressionRow = progressionFirst() + progressionPageSize;
    }
    if (button != Button::Confirm || !progressionCount)
        return Action::None;
    if (page == Page::Records && progressionTab == Collections)
        return progressionRow == 0 ? Action::BrowseCollection : Action::OpenCollection;
    if (page == Page::Collection) {
        if (progressionRow == 0) return Action::BrowseCollection;
        if (progressionRow == 1) return Action::ToggleCollectionSong;
        if (openedCollection >= 0 && progressionRow == 2) return Action::RenameCollection;
        progressionConfirmation = openedCollection >= 0 && progressionRow == 3 ?
                                  Action::DeleteCollection : Action::RemoveCollectionSong;
        progressionAccepting = false;
    }
    return Action::None;
}

Action Menu::progressionTap(int column, int row)
{
    auto within = [](int value, int start, int size) { return value >= start && value < start + size; };
    if (progressionConfirmation != Action::None) {
        namespace layout = confirmationLayout;
        bool cancel = within(column, layout::cancelLeft, layout::width);
        if (within(row, layout::top, layout::height) && (cancel || within(column, layout::acceptLeft, layout::width))) {
            progressionAccepting = !cancel;
            return progressionPress(Button::Confirm);
        }
        return Action::None;
    }
    if (within(row, progressionTabTop, progressionTabHeight) && page != Page::Collection) {
        switchProgressionTab(std::clamp(column * progressionTabs() / 320, 0, progressionTabs() - 1));
    } else if (within(row, footerTop, footerHeight)) {
        if (within(column, footerBack, footerBackWidth))
            return progressionPress(Button::Back);
        if (within(column, previousPage, pageWidth))
            return progressionPress(Button::Left);
        if (within(column, nextPage, pageWidth))
            return progressionPress(Button::Right);
        if (page == Page::Records && progressionTab == Collections && within(column, newLeft, newWidth))
            return progressionPress(Button::Favourite);
    } else if (within(row, progressionTop, progressionStep * progressionPageSize) &&
               (row - progressionTop) % progressionStep < progressionHeight &&
               within(column, progressionLeft, progressionWidth)) {
        int index = progressionFirst() + (row - progressionTop) / progressionStep;
        if (index < progressionCount) {
            progressionRow = index;
            return progressionPress(Button::Confirm);
        }
    }
    return Action::None;
}

Action Menu::tap(int column, int row)
{
    pulse = 10;
    if (page == Page::Mods) {
        int tile = ModsMenu::tileAt(column, row);
        if (tile < 0)
            return Action::None;
        focus = tile;
        return press(Button::Confirm);
    }
    if (progression())
        return progressionTap(column, row);
    if (choosingFilter) {
        int y = row - filterTop;
        bool inside = column >= filterLeft && column < filterLeft + filterWidth;
        if (inside && y >= 0 && y < filterStep * filterRows() && y % filterStep < filterHeight) {
            filterRow = y / filterStep;
            return filterPress(Button::Confirm);
        }
        // The panel around the rows ignores taps. Anywhere else closes it.
        bool panel = column >= filterLeft - 8 && column < filterLeft + filterWidth + 8 &&
                     y >= -8 && y < filterStep * filterRows() + 4;
        return panel ? Action::None : filterPress(Button::Back);
    }
    if (page == Page::Pause) {
        int y = row - pauseTop;
        if (column >= 16 && column < 304 && y >= 0 && y < pauseStep * pauseCount && y % pauseStep < pauseHeight) {
            focus = y / pauseStep;
            return press(Button::Confirm);
        }
    } else if (page == Page::Home) {
        if (row >= 2 && row < 34 && column >= 15 && column < 305)
            return press(Button::Favourite);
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
        else
            return Action::None;
        return press(Button::Confirm);
    }
    if (page == Page::Library) {
        bool second = tapFrames > 0;
        tapFrames = 0;
        if (row < LibraryCards::top) {
            if (column < LibraryCards::backWidth) return press(Button::Back);
            if (column < LibraryCards::modsRight) return press(Button::Toggle);
            if (column >= LibraryCards::filterRight) return press(Button::Favourite);
            if (column < LibraryCards::searchRight) return press(Button::Previous);
            return press(Button::Filter);
        }
        if (groups.empty() && !catalog.empty() && row >= 100 && row < 160)
            return Action::Reset;
        for (auto card : cards()) {
            int height = card.difficulty < 0 ? LibraryCards::songHeight : LibraryCards::difficultyHeight;
            if (row < card.top || row >= card.top + height - 2 || column < card.left || column >= 315)
                continue;
            if (card.difficulty < 0) {
                toggleSong(card.group);
            } else {
                if (second && onDifficulty && card.group == song && groups[song].difficulty == card.difficulty)
                    return Action::Play;
                song = card.group;
                groups[song].difficulty = card.difficulty;
                onDifficulty = true;
                targetScroll = scroll;
                tapFrames = 20;
            }
            break;
        }
    } else if (page == Page::Settings) {
        if (row >= 5 && row < 37) {
            int next = std::clamp(column / tabWidth(), 0, visibleTabs() - 1);
            if (next == tabs)
                return Action::OpenStorage;
            tab = next;
            focus = 0;
        } else if (row >= settingsBack && row < settingsBack + settingsBackHeight) {
            if (showExit() && column >= exitLeft && column < 310)
                return Action::Exit;
            if (column >= 10 && column < 10 + settingsBackWidth)
                return press(Button::Back);
        } else if (row >= settingsTop && row < settingsTop + settingStep() * settingCount()) {
            focus = (row - settingsTop) / settingStep();
            if (setting(focus) == Action::Mode || setting(focus) == Action::Offset)
                return press(column < 160 ? Button::Left : Button::Right);
            return press(Button::Confirm);
        }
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
    } else if (contact && page == Page::Library && !choosingFilter && startRow >= LibraryCards::top &&
               startRow < LibraryCards::bottom && (dragged || std::abs(row - startRow) >= 5 || std::abs(column - startColumn) >= 5)) {
        scroll = targetScroll = std::clamp(dragOrigin + startRow - row, 0, scrollLimit());
        tapFrames = 0;
        dragged = true;
    } else if (contact && (page == Page::Mods || choosingFilter) &&
               (std::abs(row - startRow) >= 5 || std::abs(column - startColumn) >= 5)) {
        dragged = true;
    } else if (!contact && touching) {
        touching = false;
        if (!dragged)
            return tap(startColumn, startRow);
    }
    touching = contact;
    if (contact && page == Page::Settings && startRow >= settingsTop &&
        startRow < settingsTop + settingStep() * settingCount()) {
        focus = (startRow - settingsTop) / settingStep();
        if (adjustable() && setting(focus) != Action::Offset) {
            int steps = setting(focus) == Action::Dim ? 10 : 20;
            int x = std::clamp(column - sliderLeft, 0, sliderWidth);
            int value = (x * steps + sliderWidth / 2) / sliderWidth * (100 / steps);
            if (dragged && sliderValue == value)
                return Action::None;
            dragged = true;
            sliderValue = value;
            return setting(focus);
        }
    }
    return Action::None;
}

}
