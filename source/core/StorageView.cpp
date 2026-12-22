#include "core/StorageView.hpp"

namespace practice {

int StorageView::count(const Storage& storage) const
{
    if (screen == Screen::Overview)
        return std::size(overview);
    if (screen == Screen::Cache)
        return std::size(cache);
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
            screen = Screen::Overview;
            first = 0;
            focus = 1;
        } else if (screen == Screen::Cache) {
            screen = Screen::Overview;
            focus = first = 0;
        } else {
            return Action::CloseStorage;
        }
        return Action::None;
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
    if (!browsing()) {
        auto action = screen == Screen::Cache ? cache[focus] : overview[focus];
        if (action == Action::None && button == Button::Confirm) {
            screen = Screen::Cache;
            focus = first = 0;
            return Action::None;
        }
        if (action == Action::StorageBudget &&
            (button == Button::Left || button == Button::Right || button == Button::Confirm)) {
            direction = button == Button::Left ? -1 : 1;
            return action;
        }
        if (button != Button::Confirm || action == Action::None)
            return Action::None;
        if (action == Action::StartWireless) {
            screen = Screen::Wireless;
            return action;
        }
        if (action == Action::ManageBeatmaps || action == Action::Import)
            return action;
        return confirm(action);
    }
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
    if (row >= footer && row < footer + 29) {
        if (column >= 10 && column < 110)
            return press(storage, Button::Back);
        if (browsing() && column >= 177 && column < 310)
            return press(storage, Button::Toggle);
    }
    if (column < 10 || column >= 310 || row < top || row >= bottom)
        return Action::None;
    int index = first + (row - top) / step;
    if (index >= count(storage))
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
