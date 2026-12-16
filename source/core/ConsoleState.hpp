#pragma once

#include "core/Menu.hpp"
#include <utility>

namespace practice {

class ConsoleLifecycle {
public:
    void interrupt() { returning = waitForNeutral = true; }
    bool pending() const { return returning; }
    bool restore() { return std::exchange(returning, false); }

    bool acceptInput(bool held)
    {
        if (!waitForNeutral)
            return true;
        waitForNeutral = held;
        return false;
    }

    static bool pauses(Page page, bool playable)
    {
        return page == Page::Countdown || (page == Page::Hidden && playable);
    }

private:
    bool returning = false;
    bool waitForNeutral = false;
};

enum class BatteryWarning { None, Low, Critical };

class BatteryMonitor {
public:
    bool due(std::uint64_t now, bool returning) const { return returning || now >= nextPoll; }
    void polled(std::uint64_t now) { nextPoll = now + 10000; }
    void sample(unsigned level, bool pluggedIn)
    {
        warning = pluggedIn || level > 2 ? BatteryWarning::None :
                  level <= 1 ? BatteryWarning::Critical : BatteryWarning::Low;
    }
    BatteryWarning current() const { return warning; }

private:
    std::uint64_t nextPoll = 0;
    BatteryWarning warning = BatteryWarning::None;
};

}
