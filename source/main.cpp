#include <3ds.h>
#include <citro2d.h>
#include <cstdio>
#include "practice.hpp"

using namespace practice;

namespace {

const u32 ink = C2D_Color32(12, 17, 33, 255);
const u32 panel = C2D_Color32(21, 30, 51, 255);
const u32 grid = C2D_Color32(37, 51, 76, 255);
const u32 mint = C2D_Color32(77, 246, 200, 255);
const u32 coral = C2D_Color32(255, 104, 116, 255);
const u32 white = C2D_Color32(240, 246, 255, 255);

struct Key {
    u32 mask;
    const char* name;
};

constexpr Key keys[] = {
    {KEY_L, "L"}, {KEY_DRIGHT, "Right"}, {KEY_R, "R"}, {KEY_DLEFT, "Left"},
    {KEY_DUP, "Up"}, {KEY_DDOWN, "Down"}, {KEY_A, "A"}, {KEY_B, "B"},
    {KEY_X, "X"}, {KEY_Y, "Y"}
};

struct PracticeView {
    Session game{static_cast<u32>(osGetTime())};
    Key buttons[2] = {keys[0], keys[1]};
    int binding = -1;
    bool debug = false;
    Point trail[8]{};
    int length = 0;
    int flash = 0;
    u32 feedback = white;
    char stats[96]{};
    C2D_TextBuf buffer = C2D_TextBufNew(512);

    void label(float center, float row, const char* message, u32 color, float size = .48f)
    {
        C2D_Text text;
        C2D_TextParse(&text, buffer, message);
        C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, center, row, 0, size, size, color);
    }

    bool input()
    {
        hidScanInput();
        u32 down = hidKeysDown();
        if (down & KEY_START) {
            game.paused = !game.paused;
            binding = -1;
            length = 0;
            return true;
        }
        if (game.paused) {
            if (binding >= 0) {
                for (Key key : keys) {
                    if ((down & key.mask) && key.mask != buttons[1 - binding].mask) {
                        buttons[binding] = key;
                        binding = -1;
                        break;
                    }
                }
            } else if (down & KEY_B) {
                return false;
            } else if (down & (KEY_X | KEY_Y)) {
                binding = (down & KEY_X) ? 0 : 1;
            } else if (down & KEY_A) {
                game = Session(static_cast<u32>(osGetTime()));
                flash = 0;
            }
            return true;
        }
        if (down & KEY_SELECT)
            debug = !debug;

        bool touching = hidKeysHeld() & KEY_TOUCH;
        touchPosition touch{};
        if (touching) {
            hidTouchRead(&touch);
            length = std::min(length + 1, 8);
            for (int index = length - 1; index > 0; --index)
                trail[index] = trail[index - 1];
            trail[0] = length == 1 ? fromTouch(touch.px, touch.py) : game.cursor;
        } else {
            length = 0;
        }
        bool pressed = down & (buttons[0].mask | buttons[1].mask);
        auto result = game.update(touching, touch.px, touch.py, pressed);
        if (flash)
            --flash;
        if (result != practice::Result::None) {
            feedback = result == practice::Result::Hit ? mint : coral;
            flash = 9;
        }
        return true;
    }

    void cursor(bool top)
    {
        Point position = screen(game.cursor, top);
        float outer = 6.f + flash * .45f;
        C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, outer + 1, ink);
        C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, outer, flash ? feedback : white);
        C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, outer - 2, ink);
        C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, 1.5f, white);
    }

    void topScreen()
    {
        C2D_DrawRectSolid(40, 0, 0, 320, 240, panel);
        char count[32];
        label(20, 94, "HIT", mint, .38f);
        std::snprintf(count, sizeof(count), "%u", game.hits);
        label(20, 111, count, white);
        label(380, 94, "MISS", coral, .38f);
        std::snprintf(count, sizeof(count), "%u", game.misses);
        label(380, 111, count, white);
        if (game.paused) {
            label(200, 56, "PAUSED", mint, .8f);
            label(200, 106, "START   Resume     /     A   Restart", white);
            label(200, 138, "B   Exit to launcher", white);
            return;
        }
        Point target = screen(game.target, true);
        C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, radius * scale, mint);
        C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, radius * scale - 2, panel);
        C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, 5, mint);
        cursor(true);
    }

    void tablet()
    {
        char message[80];
        std::snprintf(message, sizeof(message), "1   %s       /       2   %s", buttons[0].name, buttons[1].name);
        if (game.paused) {
            label(160, 44, "HIT BUTTONS", mint);
            label(160, 79, message, white, .65f);
            if (binding < 0) {
                label(160, 128, "X   Change 1       Y   Change 2", white);
            } else {
                label(160, 128, binding ? "Press an unused button for 2" : "Press an unused button for 1", mint);
            }
            label(160, 165, "L / R / D-pad / A / B / X / Y", white, .4f);
            return;
        }
        for (int column = 0; column < 320; column += 20)
            C2D_DrawRectSolid(column, 0, 0, 1, 240, grid);
        for (int row = 0; row < 240; row += 20)
            C2D_DrawRectSolid(0, row, 0, 320, 1, grid);
        label(160, 6, debug ? stats : message, mint, .4f);
        label(160, 218, "START   Pause      SELECT   Stats", white, .4f);
        for (int index = length - 1; index >= 0; --index) {
            Point point = screen(trail[index], false);
            C2D_DrawCircleSolid(point.horizontal, point.vertical, 0, 4 - index * .4f, mint);
        }
        cursor(false);
    }
};

void run(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    PracticeView view;
    if (!view.buffer)
        return;
    u64 start = svcGetSystemTick();
    unsigned frames = 0;
    while (aptMainLoop()) {
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        if (!view.input()) {
            C3D_FrameEnd(0);
            break;
        }
        if (++frames == 30) {
            u64 now = svcGetSystemTick();
            double elapsed = double(now - start) / SYSCLOCK_ARM11;
            std::snprintf(view.stats, sizeof(view.stats), "%.1f fps   %.2f ms   %lu KiB linear free",
                          frames / elapsed, elapsed * 1000 / frames, static_cast<unsigned long>(linearSpaceFree() / 1024));
            frames = 0;
            start = now;
        }
        C2D_TextBufClear(view.buffer);
        C2D_TargetClear(top, ink);
        C2D_TargetClear(bottom, ink);
        C2D_SceneBegin(top);
        view.topScreen();
        C2D_SceneBegin(bottom);
        view.tablet();
        C3D_FrameEnd(0);
    }
    C2D_TextBufDelete(view.buffer);
}

}

int main()
{
    gfxInitDefault();
    if (C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
        if (C2D_Init(C2D_DEFAULT_MAX_OBJECTS)) {
            C2D_Prepare();
            auto top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
            auto bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
            if (top && bottom)
                run(top, bottom);
            C2D_Fini();
        }
        C3D_Fini();
    }
    gfxExit();
}
