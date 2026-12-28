#pragma once

#include "beatmap/Beatmap.hpp"
#include <array>
#include <cstdint>

namespace practice {

enum class Page { Home, Library, Settings, Storage, Stats, Pause, Countdown, Hidden, Mods, Records, Collection };
class Profile;
enum class Action { None, Play, Mode, BindFirst, BindSecond, Offset, Calibrate, MusicVolume, HitVolume, UiVolume,
                    NoFail, Performance, Dim, ToggleMusic, Search, Filter, Reset, ToggleFavourite, Resume, Restart, Songs, Exit, SwitchPlayer,
                    OpenStorage, CloseStorage, StorageBudget, ManageBeatmaps, Import, CleanCache, ClearCache,
                    StartWireless, StopWireless, ResetSettings, ResetScores, ResetAppData, DeleteChart, DeleteFolder,
                    ToggleMod, ClearMods,
                    NewCollection, OpenCollection, BrowseCollection, ToggleCollectionSong, RenameCollection,
                    DeleteCollection, RemoveCollectionSong,
                    ChooseSkin };
enum class Button { None, Up, Down, Left, Right, Confirm, Back, Toggle, Previous, Next, Favourite, Filter };
enum class Filter { All, Favourites, Played, Unplayed };

struct SongGroup {
    int first;
    int count;
    int difficulty = 0;
    int catalogIndex = 0;
    unsigned lastPlay = 0;
};

struct LibraryCard {
    int group;
    int difficulty;
    int top;
    int left;
};

struct LibraryCards {
    static constexpr int top = 33, bottom = 240;
    // Right edges of the toolbar buttons. Records takes the rest.
    static constexpr int backWidth = 42, modsRight = 96, searchRight = 164, filterRight = 252;
    static constexpr int songHeight = 43, difficultyHeight = 30;
    std::array<LibraryCard, (bottom - top) / difficultyHeight + 2> rows{};
    int count = 0;
    const LibraryCard* begin() const { return rows.data(); }
    const LibraryCard* end() const { return begin() + count; }
};

struct Menu {
    static constexpr int musicColumn = 160;
    static constexpr int musicRow = 216;
    static constexpr int musicSpacing = 72;
    static constexpr int settingsTop = 44, settingsStep = 37, settingsBack = 198;
    static constexpr int settingsBackWidth = 90, settingsBackHeight = 32;
    static constexpr int sliderLeft = 121, sliderWidth = 126;
    static constexpr int tabs = 3;
    static constexpr int exitLeft = 225;
    static constexpr int filterLeft = 50, filterWidth = 220, filterTop = 41, filterStep = 36, filterHeight = 32;
    bool choosingFilter = false;
    int filterRow = 0;
    // One row for each Filter, then one to leave an active collection.
    int filterRows() const { return collectionFilter.empty() ? 4 : 5; }
    void toggleFavourite(const std::vector<Beatmap>& maps, Profile& profile);
    bool fromLauncher = false;
    bool showExit() const { return fromLauncher && page == Page::Settings && settingsOrigin == Page::Home; }
    int visibleTabs() const { return tabs + (settingsOrigin == Page::Home); }
    int tabWidth() const { return 320 / visibleTabs(); }
    int tab = 0;
    int sliderValue = -1;
    int settingCount() const;
    int settingStep() const { return tab == 1 ? 30 : settingsStep; }
    Action setting(int row) const;
    bool adjustable() const;
    static constexpr int pauseTop = 8, pauseStep = 48, pauseHeight = 41, pauseCount = 4;
    Page page = Page::Home;
    std::vector<SongGroup> groups;
    Filter filter = Filter::All;
    std::string query;
    std::string collectionFilter;
    int song = 0;
    int expanded = -1;
    bool onDifficulty = false;
    int focus = 0;
    int age = 0;
    int pulse = 0;
    int focusPulse = 0;
    int direction = 1;
    int circles = 0, sliders = 0, spinners = 0;

    static constexpr int progressionTop = 41, progressionStep = 31, progressionPageSize = 5;
    static constexpr int progressionLeft = 7, progressionWidth = 306, progressionHeight = 28;
    static constexpr int progressionTabTop = 5, progressionTabHeight = 30;
    static constexpr int footerTop = 205, footerHeight = 30, footerBack = 5, footerBackWidth = 60;
    static constexpr int previousPage = 69, nextPage = 149, pageWidth = 34;
    static constexpr int newLeft = 220, newWidth = 93;
    enum RecordTab { MyScores, Miis, ByMods, Collections, recordTabs };
    enum StatsTab { Overview, History, Achievements, statsTabs };
    int progressionTab = 0, progressionRow = 0, progressionCount = 0;
    int openedCollection = -1;
    Action progressionConfirmation = Action::None;
    bool progressionAccepting = false;
    int progressionTabs() const { return page == Page::Stats ? int(statsTabs) : int(recordTabs); }
    bool libraryContext() const { return page == Page::Library || page == Page::Mods || page == Page::Records || page == Page::Collection; }
    bool progression() const { return page == Page::Stats || page == Page::Records || page == Page::Collection; }
    int progressionFirst() const { return progressionRow / progressionPageSize * progressionPageSize; }
    int collectionActions() const { return openedCollection < 0 ? 2 : 4; }
    void progressionRows(int count);
    void openCollection(int index);
    void returnToCollections();

    void group(const std::vector<Beatmap>& maps);
    void refresh(const std::vector<Beatmap>& maps, const Profile& profile);
    int track() const { return groups.empty() ? -1 : groups[song].first; }
    void show(Page destination);
    // Storage is the last tab: go on to a Settings tab, or Home when there is none.
    void leaveStorage(int next);
    bool paused() const;
    void startResume(std::uint64_t nowMs);
    bool updateResume(std::uint64_t nowMs);
    int countdown() const { return seconds; }
    int selected() const;
    LibraryCards cards() const;
    int scrollLimit() const;
    int scrollPosition() const { return scroll; }
    void tick();
    void move(int delta);
    Action press(Button button);
    Action touch(bool contact, int column, int row);
    void cancelTouch() { touching = false; tapFrames = 0; sliderValue = -1; }

private:
    Page settingsOrigin = Page::Home;
    std::uint64_t resumeStart = 0;
    int seconds = 0;
    int scroll = 0, targetScroll = 0;
    int opening = 0;
    int dragOrigin = 0;
    int tapFrames = 0;
    int expandedHeight() const;
    void toggleSong(int index);
    void stepRow(int step);
    void reveal(bool immediate);
    std::vector<SongGroup> catalog;
    int remembered = 0;
    void rememberSelection();
    bool touching = false;
    bool dragged = false;
    int startRow = 0;
    int startColumn = 0;
    Action tap(int column, int row);
    void openFilters();
    Action filterPress(Button button);
    Action progressionPress(Button button);
    Action progressionTap(int column, int row);
    void switchProgressionTab(int next);
};

}
