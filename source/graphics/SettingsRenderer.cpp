#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include "input/Keys.hpp"
#include <cstdio>

namespace practice {
namespace {

const u32 pink = C2D_Color32(248, 10, 100, 255);
const u32 cyan = C2D_Color32(23, 239, 246, 255);
const u32 slate = C2D_Color32(56, 59, 105, 255);
const u32 navy = C2D_Color32(15, 17, 51, 255);
const u32 white = C2D_Color32(255, 255, 255, 255);

void calibrationScreen(const Canvas& canvas, const Calibration& cal)
{
    char line[64];
    canvas.text("Timing calibration", 160, 24, 24, 300, white, true);
    if (cal.ready()) {
        std::snprintf(line, sizeof(line), "%+d ms", cal.offset);
        canvas.text(line, 160, 95, 50, 270, cyan, true);
        canvas.text("Tap or press A to apply", 160, 158, 20, 300, white, true);
    } else {
        C2D_DrawCircleSolid(160, 100, 0, 46, cal.phase < 90 ? pink : slate);
        std::snprintf(line, sizeof(line), "%d / %d", cal.count, Calibration::required);
        canvas.text(line, 160, 100, 23, 83, white, true);
        canvas.text("Tap or press A, L or R on each beat", 160, 166, 17, 304, cyan, true);
        canvas.text("Listen for two beats before starting", 160, 185, 15, 300, white, true);
    }
    rounded(12, Menu::settingsBack, 296, 32, 9, slate);
    canvas.text("B   Cancel", 160, 213, 18, 275, white, true);
}

}

void Renderer::settings()
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    if (app.calibration.active) {
        calibrationScreen(canvas, app.calibration);
        return;
    }
    const auto& menu = app.menu;
    const auto& controls = app.controls;
    const char* tabs[] = {"Controls", "Audio", "Gameplay", "Visuals", "Storage"};
    int width = menu.tabWidth();
    for (int i = 0; i < menu.visibleTabs(); ++i) {
        rounded(width * i + 2, 5, width - 4, 31, 8, menu.tab == i ? pink : slate);
        canvas.text(tabs[i], width * i + width / 2, 20, 16, width - 8, white, true);
    }
    for (int i = 0; i < menu.settingCount(); ++i) {
        int step = menu.settingStep();
        int y = Menu::settingsTop + step * i;
        int center = y + (step - 4) / 2;
        rounded(10, y, 300, step - 4, 8, menu.focus == i ? pink : slate);
        char value[48]{};
        const char* label = "";
        int percent = -1;
        switch (menu.setting(i)) {
        case Action::Mode:
            label = "Input mode";
            std::snprintf(value, sizeof(value), "<  %s  >", modeName());
            break;
        case Action::BindFirst:
        case Action::BindSecond: {
            int index = menu.setting(i) == Action::BindFirst ? 0 : 1;
            label = index ? "Hit button 2" : "Hit button 1";
            std::snprintf(value, sizeof(value), "%s", keys[controls.buttons[index]].name);
            break;
        }
        case Action::MusicVolume: label = "Music"; percent = controls.musicVolume; break;
        case Action::HitVolume: label = "Hitsounds"; percent = controls.hitVolume; break;
        case Action::UiVolume: label = "Menu sounds"; percent = controls.uiVolume; break;
        case Action::Dim: label = "BG dim"; percent = controls.backgroundDim; break;
        case Action::Offset:
            label = "Timing offset";
            std::snprintf(value, sizeof(value), "<  %+d ms  >", controls.offset);
            break;
        case Action::Calibrate: label = "Calibrate timing"; break;
        case Action::NoFail:
            label = menu.paused() ? "No Fail on restart" : "No Fail";
            std::snprintf(value, sizeof(value), "%s", controls.noFail ? "ON" : "OFF");
            break;
        case Action::Performance:
            label = "Performance stats";
            std::snprintf(value, sizeof(value), "%s", controls.performance ? "ON" : "OFF");
            break;
        default: break;
        }
        canvas.text(label, 21, center, 18, percent >= 0 ? 88 : 170, white);
        if (percent >= 0) {
            float fill = Menu::sliderWidth * percent / 100.f;
            rounded(Menu::sliderLeft - 4, center - 4, Menu::sliderWidth + 8, 8, 4, navy);
            C2D_DrawRectSolid(Menu::sliderLeft, center - 2, 0, fill, 4, cyan);
            C2D_DrawCircleSolid(Menu::sliderLeft + fill, center, 0, 6, white);
            std::snprintf(value, sizeof(value), "%d%%", percent);
        }
        if (value[0])
            canvas.text(value, percent >= 0 ? 280 : 242, center, 18, percent >= 0 ? 47 : 116, white, true);
    }
    int back = menu.settingCount();
    bool split = menu.showExit();
    rounded(10, Menu::settingsBack, split ? Menu::exitLeft - 18 : 300, 32, 9, menu.focus == back ? pink : slate);
    canvas.text("B   Back", split ? 49 : 64, 213, 17, split ? 66 : 91, white, true);
    canvas.text(app.saveFailed ? "Settings not saved" : "L / R   Change tab",
                split ? 148 : 212, 213, 16, split ? 124 : 170, cyan, true);
    if (split) {
        rounded(Menu::exitLeft, Menu::settingsBack, 310 - Menu::exitLeft, 32, 9, menu.focus > back ? pink : slate);
        canvas.text("Exit", 267, 213, 17, 72, white, true);
    }
}

}
