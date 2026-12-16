#include "core/Application.hpp"

namespace practice {

void Application::flushControlSlider()
{
    if (sliderDirty) {
        saveControls();
        sliderDirty = false;
    }
}

void Application::pausePlay(bool includeMenuSound)
{
    chart.interruptInput();
    music.pause(true);
    audio.clear(includeMenuSound);
    menu.show(Page::Pause);
    length = 0;
}

void Application::interruptConsole()
{
    console.interrupt();
    if (ConsoleLifecycle::pauses(menu.page, !chart.finished() && !music.error())) {
        pausePlay(true);
    } else {
        music.pause(true);
        audio.clear(true);
    }

    if (wireless.active()) {
        // Let the transfer worker unwind its staging files on cancellation.
        wirelessInterrupted = true;
        wireless.requestStop();
    }
    if (storagePending == Action::StartWireless) {
        storagePending = Action::None;
        storageView.closeWireless();
        storageMessage = "Wireless start canceled during suspend";
    }

    flushControlSlider();
    menu.cancelTouch();
    storageView.cancelTouch();
    menuPad = {};
    waitForLift = true;
    binding = -1;
    calibration.active = false;
    loading = false;
    pauseAfterRestart = restarting;
}

bool Application::restoreConsole()
{
    if (!console.restore())
        return false;
    if (menu.page != Page::Hidden && menu.page != Page::Storage && !menu.paused())
        music.pause(controls.menuMusicPaused);
    return true;
}

void Application::pollBattery(std::uint64_t now, bool returning)
{
    if (!battery.due(now, returning))
        return;
    battery.polled(now);
    u8 level = 0;
    bool pluggedIn = false;
    if (R_FAILED(PTMU_GetBatteryLevel(&level)))
        return;
    if (R_FAILED(PTMU_GetAdapterState(&pluggedIn))) {
        u8 charging = 0;
        if (R_FAILED(PTMU_GetBatteryChargeState(&charging)))
            return;
        pluggedIn = charging != 0;
    }
    battery.sample(level, pluggedIn);
}

}
