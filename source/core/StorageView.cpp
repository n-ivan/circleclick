#include "core/StorageView.hpp"

namespace practice {

int StorageView::count(const Storage& storage) const
{
    if (screen == Screen::Overview)
        return std::size(overview);
    if (screen == Screen::Cache)
        return std::size(cache);
    if (screen == Screen::Reset)
        return std::size(reset);
    if (screen == Screen::Folders)
        return storage.folders.size();
    if (screen == Screen::Wireless)
        return 0;
    const auto* selected = storage.find(folder);
    return selected ? selected->charts.size() : 0;
}

void StorageView::reveal(int count)
{
    focus = std::clamp(focus, 0, std::max(0, count - 1));
    first = std::clamp(first, std::max(0, focus - rows + 1), std::min(focus, std::max(0, count - rows)));
}

void StorageView::showFolders(const Storage& storage)
{
    screen = Screen::Folders;
    focus = folderFocus;
    first = 0;
    reveal(count(storage));
}

void StorageView::showOverview(int row)
{
    screen = Screen::Overview;
    focus = row;
    first = 0;
}

void StorageView::refresh(const Storage& storage)
{
    if (screen == Screen::Charts && !storage.find(folder))
        showFolders(storage);
    reveal(count(storage));
}

Action StorageView::confirm(Action action)
{
    confirmation = action;
    confirmYes = false;
    return Action::None;
}

Action StorageView::press(const Storage& storage, Button button)
{
    if (screen == Screen::Wireless && confirmation == Action::None) {
        if (button != Button::Back)
            return Action::None;
        return receiving ? confirm(Action::StopWireless) : Action::StopWireless;
    }
    if (confirmation != Action::None) {
        if (button == Button::Back) {
            confirmation = Action::None;
        } else if (button == Button::Left || button == Button::Right) {
            confirmYes = button == Button::Right;
        } else if (button == Button::Confirm) {
            auto action = confirmation;
            confirmation = Action::None;
            return confirmYes ? action : Action::None;
        }
        return Action::None;
    }
    if (button == Button::Back) {
        if (screen == Screen::Charts) {
            showFolders(storage);
        } else if (screen == Screen::Folders) {
            folderFocus = focus;
            showOverview(2);
        } else if (screen == Screen::Cache) {
            showOverview(cacheRow);
        } else if (screen == Screen::Reset) {
            showOverview(resetRow);
        } else {
            leaveTab = -1;
            return Action::CloseStorage;
        }
        return Action::None;
    }
    if (screen == Screen::Overview && (button == Button::Previous || button == Button::Next)) {
        leaveTab = button == Button::Previous ? Menu::tabs - 1 : 0;
        return Action::CloseStorage;
    }
    int size = count(storage);
    if (!size)
        return Action::None;
    if (button == Button::Up || button == Button::Down || button == Button::Previous || button == Button::Next) {
        int step = button == Button::Up || button == Button::Previous ? -1 : 1;
        focus += step * (button == Button::Previous || button == Button::Next ? rows : 1);
        reveal(size);
        return Action::None;
    }
    if (screen == Screen::Overview) {
        if (button != Button::Confirm)
            return Action::None;
        if (focus == cacheRow || focus == resetRow) {
            screen = focus == cacheRow ? Screen::Cache : Screen::Reset;
            focus = first = 0;
            return Action::None;
        }
        if (overview[focus] == Action::StartWireless)
            screen = Screen::Wireless;
        return overview[focus];
    }
    if (screen == Screen::Cache) {
        if (cache[focus] == Action::StorageBudget &&
            (button == Button::Left || button == Button::Right || button == Button::Confirm)) {
            direction = button == Button::Left ? -1 : 1;
            return cache[focus];
        }
        return button == Button::Confirm ? confirm(cache[focus]) : Action::None;
    }
    if (screen == Screen::Reset)
        return button == Button::Confirm ? confirm(reset[focus]) : Action::None;
    if (button == Button::Toggle)
        return confirm(screen == Screen::Folders ? Action::DeleteFolder : Action::DeleteChart);
    if (button == Button::Confirm && screen == Screen::Folders) {
        folderFocus = focus;
        folder = storage.folders[focus].name;
        screen = Screen::Charts;
        focus = first = 0;
    } else if (button == Button::Confirm && screen == Screen::Charts) {
        return confirm(Action::DeleteChart);
    }
    return Action::None;
}

Action StorageView::tap(const Storage& storage, int column, int row)
{
    if (confirmation != Action::None) {
        if (row >= 145 && row < 182 && ((column >= 20 && column < 155) || (column >= 165 && column < 300))) {
            confirmYes = column >= 160;
            return press(storage, Button::Confirm);
        }
        return Action::None;
    }
    if (row >= footer && row < footer + footerHeight) {
        if (column >= 10 && column < 110)
            return press(storage, Button::Back);
        if (browsing() && column >= 160 && column < 310)
            return press(storage, Button::Toggle);
    }
    if (screen == Screen::Overview && row >= 5 && row < 37) {
        const int tab = column / (320 / (Menu::tabs + 1));
        if (tab >= Menu::tabs)
            return Action::None;
        leaveTab = tab;
        return Action::CloseStorage;
    }
    if (column < 10 || column >= 310 || row < rowTop() || row >= rowTop() + rowStep() * rows)
        return Action::None;
    int index = first + (row - rowTop()) / rowStep();
    // The gap between two rows belongs to neither.
    if (index >= count(storage) || (row - rowTop()) % rowStep() >= rowStep() - 2)
        return Action::None;
    focus = index;
    if (screen == Screen::Charts)
        return Action::None;
    return press(storage, focus == 0 && screen == Screen::Cache && column < 160 ? Button::Left : Button::Confirm);
}

Action StorageView::touch(const Storage& storage, bool contact, int column, int row)
{
    if (contact && !touching) {
        touchColumn = column;
        touchRow = row;
        touchFirst = first;
        dragged = false;
    }
    if (contact && (std::abs(column - touchColumn) > 8 || std::abs(row - touchRow) > 8))
        dragged = true;
    if (contact && dragged && confirmation == Action::None && browsing() &&
        touchRow >= top && touchRow < bottom) {
        int size = count(storage);
        first = std::clamp(touchFirst + (touchRow - row) / step, 0, std::max(0, size - rows));
        focus = std::clamp(focus, first, first + rows - 1);
    }
    if (!contact && touching) {
        touching = false;
        if (!dragged)
            return tap(storage, touchColumn, touchRow);
    }
    touching = contact;
    return Action::None;
}

}
