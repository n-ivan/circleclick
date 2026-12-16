#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include "core/ModsMenu.hpp"
#include <cstdio>

namespace practice {
namespace {
const u32 ink = C2D_Color32(10, 13, 35, 255);
const u32 panel = C2D_Color32(24, 29, 64, 255);
const u32 selected = C2D_Color32(24, 69, 86, 255);
const u32 edge = C2D_Color32(66, 73, 119, 255);
const u32 accent = C2D_Color32(87, 244, 225, 255);
const u32 pink = C2D_Color32(255, 123, 170, 255);
const u32 soft = C2D_Color32(184, 193, 238, 255);
const u32 white = C2D_Color32(248, 250, 255, 255);
}

void Renderer::modsScreen(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    unsigned mods = app.controls.activeMods();
    int focus = app.menu.focus;
    auto label = modLabel(mods);
    if (top) {
        C2D_DrawRectSolid(0, 0, 0, 400, 240, ink);
        canvas.text("Gameplay mods", 16, 27, 32, 235);
        rounded(261, 14, 124, 26, 8, mods ? selected : panel);
        canvas.text(label.empty() ? "None active" : label.c_str(), 323, 26, 16, 108,
                    mods ? accent : soft, true);
        rounded(15, 53, 181, 70, 10, panel);
        rounded(204, 53, 181, 70, 10, panel);
        char line[64];
        canvas.text("Score multiplier", 30, 71, 16, 153, soft);
        std::snprintf(line, sizeof(line), "%.2fx", modMultiplier(mods));
        canvas.text(line, 29, 98, 30, 151, accent);
        canvas.text("Playback rate", 219, 71, 16, 153, soft);
        std::snprintf(line, sizeof(line), "%.2fx", modRate(mods));
        canvas.text(line, 218, 98, 30, 151, accent);

        rounded(15, 134, 370, 92, 10, panel);
        if (focus < ModsMenu::clear) {
            const auto& choice = ModsMenu::choices[focus];
            bool enabled = (mods & choice.mod) != 0;
            canvas.text(choice.name, 29, 155, 23, 242);
            canvas.text(enabled ? "ON" : "OFF", 347, 155, 16, 42, enabled ? accent : soft, true);
            canvas.text(choice.description, 30, 184, 15, 338);
            unsigned removed = enabled ? 0 : mods & ~toggleMod(mods, choice.mod);
            if (removed) {
                std::snprintf(line, sizeof(line), "Replaces %s", modLabel(removed).c_str());
                canvas.text(line, 30, 207, 15, 338, pink);
            }
        } else if (focus == ModsMenu::clear) {
            canvas.text("Clear all", 29, 155, 23, 242);
            canvas.text("Turn off every mod, including No Fail.", 30, 184, 15, 338);
        } else {
            canvas.text("Return to library", 29, 155, 23, 242);
            canvas.text("Your active mods apply to the next chart.", 30, 184, 15, 338);
        }
        return;
    }
    C2D_DrawRectSolid(0, 0, 0, 320, 240, ink);
    canvas.text("Mods", 11, 19, 24, 90);
    canvas.text(app.saveFailed ? "Settings not saved" : "A  Toggle   /   B or X  Close",
                217, 19, 14, 185, app.saveFailed ? pink : soft, true);
    for (int tile = 0; tile < ModsMenu::count; ++tile) {
        int x = ModsMenu::column(tile), y = ModsMenu::row(tile);
        bool isMod = tile < ModsMenu::clear;
        bool enabled = isMod && (mods & ModsMenu::choices[tile].mod);
        u32 border = focus == tile ? white : enabled ? accent : edge;
        rounded(x, y, ModsMenu::width, ModsMenu::height, 8, border);
        rounded(x + 1, y + 1, ModsMenu::width - 2, ModsMenu::height - 2, 7, enabled ? selected : panel);
        if (isMod) {
            const auto& choice = ModsMenu::choices[tile];
            bool replaces = !enabled && (mods & ~toggleMod(mods, choice.mod));
            rounded(x + 6, y + 6, 30, 22, 5, enabled ? accent : replaces ? pink : edge);
            canvas.text(modLabel(choice.mod).c_str(), x + 21, y + 16, 15, 25, enabled || replaces ? ink : white, true);
            canvas.text(choice.name, x + 43, y + 16, 17, 97, enabled ? accent : white);
        } else {
            canvas.text(tile == ModsMenu::clear ? "Clear all" : "Done", x + ModsMenu::width / 2, y + 16, 18, 130,
                        tile == ModsMenu::clear && !mods ? soft : white, true);
        }
    }
}

}
