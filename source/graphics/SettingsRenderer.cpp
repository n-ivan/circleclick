#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include "core/Application.hpp"
#include "input/Keys.hpp"
#include <cstdio>

namespace practice {
namespace {

using namespace palette;

void calibrationScreen(const Canvas& canvas, const Calibration& cal)
{
    char line[64];
    canvas.text("Timing calibration", 160, 24, 24, 300, white, true);
    if (cal.ready()) {
        std::snprintf(line, sizeof(line), "%+d ms", cal.offset);
        canvas.text(line, 160, 95, 50, 270, cyan, true);
        canvas.prompt({"A"}, "or tap to apply", 160, 158, 19, 300, white, true);
    } else {
        C2D_DrawCircleSolid(160, 100, 0, 46, cal.phase < 90 ? pink : slate);
        std::snprintf(line, sizeof(line), "%d / %d", cal.count, Calibration::required);
        canvas.text(line, 160, 100, 23, 83, white, true);
        canvas.prompt({"A", "L", "R"}, "or tap on each beat", 160, 166, 16, 304, cyan, true);
        canvas.text("Listen for two beats before starting", 160, 185, 15, 300, white, true);
    }
    rounded(12, Menu::settingsBack, 296, 32, 9, slate);
    canvas.prompt({"B"}, "Cancel", 160, 213, 17, 275, white, true);
}

}

void settingsTabs(const Canvas& canvas, const Menu& menu, int selected)
{
    const char* tabs[] = {"Controls", "Audio", "Gameplay", "Storage"};
    static_assert(std::size(tabs) == Menu::tabs + 1);
    int width = menu.tabWidth();
    for (int i = 0; i < menu.visibleTabs(); ++i) {
        rounded(width * i + 2, 5, width - 4, 31, 8, selected == i ? accent : slate);
        canvas.text(tabs[i], width * i + width / 2, 20, 16, width - 8, white, true);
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
    settingsTabs(canvas, menu, menu.tab);
    for (int i = 0; i < menu.settingCount(); ++i) {
        int step = menu.settingStep();
        int y = Menu::settingsTop + step * i;
        int center = y + (step - 4) / 2;
        rounded(10, y, 300, step - 4, 8, menu.focus == i ? accent : slate);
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
        case Action::Dim: label = "Background dim"; percent = controls.backgroundDim; break;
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
        case Action::ChooseSkin: label = "Skin"; break;
        default: break;
        }
        if (menu.setting(i) == Action::ChooseSkin) {
            const auto& name = controls.skin;
            canvas.name(!skinSettled() ? "Loading..." : name.empty() ? "Built-in" : name.c_str(), 200, center, 18, 180, white, true);
            canvas.text(">", 296, center, 18, 12, white, true);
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
    int height = Menu::settingsBackHeight, center = Menu::settingsBack + height / 2;
    rounded(10, Menu::settingsBack, Menu::settingsBackWidth, height, 9, menu.focus == back ? accent : slate);
    canvas.prompt({"B"}, "Back", 10 + Menu::settingsBackWidth / 2, center, 16, Menu::settingsBackWidth - 12, white, true);
    int hint = split ? 162 : 205, room = split ? 116 : 190;
    if (app.saveFailed)
        canvas.text("Settings not saved", hint, center, 16, room, alert, true);
    else
        canvas.prompt({"L", "R"}, "Change tab", hint, center, 15, room, cyan, true);
    if (split) {
        rounded(Menu::exitLeft, Menu::settingsBack, 310 - Menu::exitLeft, height, 9, menu.focus > back ? accent : slate);
        canvas.text("Exit", 267, center, 17, 72, white, true);
    }
}

}
