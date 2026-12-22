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
    const auto& test = app.benchmark;
    if (test.active()) {
        char line[100];
        canvas.text("Performance benchmark", 160, 19, 23, 298, white, true);
        if (test.phase == Benchmark::Done) {
            if (test.message) {
                canvas.text(test.message, 160, 104, 19, 304, pink, true);
            } else {
                canvas.text("Mode                    FPS      Low 1%      Drops     U", 160, 42, 14, 298, cyan, true);
                for (const auto& row : test.report.rows) {
                    if (row.pass < 0) continue;
                    int y = 61 + row.pass * 21;
                    std::snprintf(line, sizeof(line), "%d / %d", row.format.pixelWidth(), row.format.fps);
                    canvas.text(row.pass ? line : "Static", 13, y, 15, 74, white);
                    std::snprintf(line, sizeof(line), "%.1f", row.fps);
                    canvas.text(line, 110, y, 15, 46, white, true);
                    std::snprintf(line, sizeof(line), "%.1f", row.low);
                    canvas.text(line, 170, y, 15, 46, white, true);
                    std::snprintf(line, sizeof(line), "%d", row.expected - row.shown);
                    canvas.text(line, 238, y, 15, 45, white, true);
                    std::snprintf(line, sizeof(line), "%u", row.underruns);
                    canvas.text(line, 288, y, 15, 32, white, true);
                }
                canvas.text("CSV saved: Wireless transfer > Storage", 160, 192, 15, 298, cyan, true);
            }
            canvas.text("B   Back", 160, 219, 18, 290, white, true);
        } else {
            canvas.text(app.selected.title.c_str(), 160, 56, 20, 292, white, true);
            canvas.text(app.selected.version.c_str(), 160, 81, 16, 290, cyan, true);
            if (test.phase == Benchmark::Ready) {
                if (test.compare) {
                    auto format = test.report.installed;
                    std::snprintf(line, sizeof(line), "Static vs %dx%d / %d fps (1 min)",
                                  format.pixelWidth(), format.pixelHeight(), format.fps);
                }
                canvas.text(test.compare ? line : "SD test + 6 Autoplay runs (about 4 min)", 160, 116, 16, 302, white, true);
                canvas.text("Set full 3D and keep the lid open", 160, 143, 17, 300, pink, true);
                canvas.text("A   Start        B   Cancel", 160, 213, 18, 295, white, true);
            } else {
                canvas.text(test.phase == Benchmark::Silent ? "1/2   SD reads without audio" :
                            test.phase == Benchmark::WithMusic ? "2/2   SD reads with music" :
                            test.phase == Benchmark::Stopping ? "Stopping..." : "Loading chart...",
                            160, 124, 18, 296, cyan, true);
                int block = test.block;
                if (test.probing() && block > 0) {
                    std::snprintf(line, sizeof(line), "%d KiB blocks", block);
                    canvas.text(line, 160, 151, 17, 290, white, true);
                }
                if (test.phase != Benchmark::Stopping)
                    canvas.text("B   Cancel", 160, 213, 18, 295, white, true);
            }
        }
        return;
    }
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
        case Action::RunBenchmark: label = "Performance benchmark"; break;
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
