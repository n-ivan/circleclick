#pragma once

#include "core/Menu.hpp"
#include "storage/Storage.hpp"

namespace practice {

struct StorageView {
    enum class Screen { Overview, Cache, Folders, Charts, Wireless };
    static constexpr int top = 24, step = 24, rows = 7, bottom = top + step * rows;
    static constexpr int footer = 197;
    static constexpr Action overview[] = {Action::None, Action::ManageBeatmaps, Action::Import,
                                          Action::StartWireless, Action::ResetSettings, Action::ResetScores,
                                          Action::ResetAppData};
    static constexpr Action cache[] = {Action::StorageBudget, Action::CleanCache, Action::ClearCache};
    Screen screen = Screen::Overview;
    std::string folder;
    int focus = 0;
    int first = 0;
    int direction = 1;
    Action confirmation = Action::None;
    bool confirmYes = false;
    bool receiving = false; // a song is arriving over wireless, so stopping asks first

    void showFolders(const Storage& storage);
    void closeWireless() { screen = Screen::Overview; confirmation = Action::None; cancelTouch(); }
    void refresh(const Storage& storage);
    Action press(const Storage& storage, Button button);
    Action touch(const Storage& storage, bool contact, int column, int row);
    void cancelTouch() { touching = false; }
    int count(const Storage& storage) const;
    bool browsing() const { return screen == Screen::Folders || screen == Screen::Charts; }

private:
    int folderFocus = 0;
    bool touching = false, dragged = false;
    int touchColumn = 0, touchRow = 0, touchFirst = 0;
    void reveal(int count);
    Action confirm(Action action);
    Action tap(const Storage& storage, int column, int row);
};

}
