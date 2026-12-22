#pragma once

#include "core/Menu.hpp"
#include "storage/Storage.hpp"

namespace practice {

struct StorageView {
    enum class Screen { Overview, Cache, Reset, Folders, Charts, Wireless };
    // Song and difficulty lists.
    static constexpr int top = 24, step = 25, rows = 6, bottom = top + step * rows;
    // The overview, under the Settings tabs, and the short screens it opens.
    static constexpr int menuTop = 40, menuStep = 28;
    static constexpr int footer = 197, footerHeight = 29;
    // Overview entries without an action open another screen.
    static constexpr int cacheRow = 3, resetRow = 4;
    static constexpr Action overview[] = {Action::StartWireless, Action::Import, Action::ManageBeatmaps,
                                          Action::None, Action::None};
    static constexpr Action cache[] = {Action::StorageBudget, Action::CleanCache, Action::ClearCache};
    static constexpr Action reset[] = {Action::ResetSettings, Action::ResetScores, Action::ResetAppData};
    Screen screen = Screen::Overview;
    std::string folder;
    int focus = 0;
    int first = 0;
    int direction = 1;
    Action confirmation = Action::None;
    bool confirmYes = false;
    // The Settings tab to show after CloseStorage, or -1 for Home.
    int leaveTab = -1;
    bool receiving = false; // a song is arriving over wireless, so stopping asks first

    void showFolders(const Storage& storage);
    void closeWireless() { screen = Screen::Overview; confirmation = Action::None; cancelTouch(); }
    void refresh(const Storage& storage);
    Action press(const Storage& storage, Button button);
    Action touch(const Storage& storage, bool contact, int column, int row);
    void cancelTouch() { touching = false; }
    int count(const Storage& storage) const;
    bool browsing() const { return screen == Screen::Folders || screen == Screen::Charts; }
    int rowTop() const { return browsing() ? top : menuTop; }
    int rowStep() const { return browsing() ? step : menuStep; }

private:
    int folderFocus = 0;
    bool touching = false, dragged = false;
    int touchColumn = 0, touchRow = 0, touchFirst = 0;
    void reveal(int count);
    void showOverview(int row);
    Action confirm(Action action);
    Action tap(const Storage& storage, int column, int row);
};

}
