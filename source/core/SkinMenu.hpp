#pragma once

#include "core/Menu.hpp"
#include <string>
#include <vector>

namespace practice {

// The list opened from Settings. Moving through it previews a skin, and only Use keeps it.
class SkinMenu {
public:
    enum class Event { None, Moved, Use, Remove, Closed };
    static constexpr int top = 38, step = 30, height = 27, rows = 5;
    static constexpr int footer = 197, footerHeight = 32;
    static constexpr int backLeft = 10, backWidth = 80, removeLeft = 96, removeWidth = 104, useLeft = 206, useWidth = 104;

    // Skins by folder name. The built-in look has no name and is always first.
    // Only the current skin is known until fill brings the rest.
    void open(const std::string& current);
    // Keeps the focused skin, or moves to the built-in look if it isn't listed.
    void fill(std::vector<std::string> skins);
    // Drops the focused skin and keeps the place in the list.
    void dropFocused();
    bool active() const { return isOpen; }
    void close() { isOpen = confirming = false; }
    Event press(Button button);
    Event tap(int x, int y);

    const std::string& focused() const { return names[focus]; }
    bool removable() const { return focus > 0; }
    std::vector<std::string> names{std::string{}};
    int focus = 0, first = 0;
    bool confirming = false, accepting = false, reading = false;
    const char* message = nullptr;

private:
    bool isOpen = false;
    Event moveTo(int row);
};

}
