#include "core/SkinMenu.hpp"
#include "core/ConfirmationLayout.hpp"
#include <algorithm>

namespace practice {

void SkinMenu::open(const std::string& current)
{
    names = {std::string{}};
    if (!current.empty())
        names.push_back(current);
    focus = first = 0;
    moveTo(names.size() - 1);
    confirming = false;
    reading = isOpen = true;
    message = nullptr;
}

void SkinMenu::fill(std::vector<std::string> skins)
{
    const auto current = focused();
    const auto* shown = message;
    names = std::move(skins);
    names.insert(names.begin(), std::string{});
    const auto found = std::find(names.begin(), names.end(), current);
    if (found == names.end())
        confirming = false;
    moveTo(found == names.end() ? 0 : int(found - names.begin()));
    reading = false;
    message = shown;
}

void SkinMenu::dropFocused()
{
    if (removable())
        names.erase(names.begin() + focus);
    moveTo(focus);
}

SkinMenu::Event SkinMenu::moveTo(int row)
{
    const int count = names.size(), previous = focus;
    focus = std::clamp(row, 0, count - 1);
    first = std::clamp(first, std::max(0, focus - rows + 1), std::min(focus, std::max(0, count - rows)));
    if (focus == previous)
        return Event::None;
    message = nullptr;
    return Event::Moved;
}

SkinMenu::Event SkinMenu::press(Button button)
{
    if (confirming) {
        if (button == Button::Left || button == Button::Right) {
            accepting = button == Button::Right;
            return Event::Moved;
        }
        if (button != Button::Back && button != Button::Confirm)
            return Event::None;
        confirming = false;
        return button == Button::Confirm && accepting ? Event::Remove : Event::Moved;
    }
    switch (button) {
    case Button::Up: return moveTo(focus - 1);
    case Button::Down: return moveTo(focus + 1);
    case Button::Left:
    case Button::Previous: return moveTo(focus - rows);
    case Button::Right:
    case Button::Next: return moveTo(focus + rows);
    case Button::Confirm: return Event::Use;
    case Button::Back:
        close();
        return Event::Closed;
    case Button::Toggle:
        if (!removable())
            return Event::None;
        confirming = true;
        accepting = false;
        return Event::Moved;
    default: return Event::None;
    }
}

SkinMenu::Event SkinMenu::tap(int x, int y)
{
    const auto within = [](int value, int start, int size) { return value >= start && value < start + size; };
    if (confirming) {
        namespace layout = confirmationLayout;
        const bool cancel = within(x, layout::cancelLeft, layout::width);
        if (!within(y, layout::top, layout::height) || (!cancel && !within(x, layout::acceptLeft, layout::width)))
            return Event::None;
        accepting = !cancel;
        return press(Button::Confirm);
    }
    if (within(y, footer, footerHeight)) {
        if (within(x, backLeft, backWidth))
            return press(Button::Back);
        if (within(x, removeLeft, removeWidth))
            return press(Button::Toggle);
        return within(x, useLeft, useWidth) ? press(Button::Confirm) : Event::None;
    }
    const int row = first + (y - top) / step;
    if (x < 10 || x >= 310 || !within(y, top, step * rows) || (y - top) % step >= height || row >= int(names.size()))
        return Event::None;
    return moveTo(row);
}

}
