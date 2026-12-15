#include <3ds.h>
#include <citro2d.h>
#include <cstdio>
#include <sys/stat.h>
#include "controls.hpp"
#include "metronome.hpp"
#include "music.hpp"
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

static_assert(sizeof(keys) / sizeof(keys[0]) == Controls::keyCount);
constexpr char configPath[] = "sdmc:/3ds/circleclick/controls.cfg";

struct PracticeView {
    Session game{static_cast<u32>(osGetTime())};
    Controls controls;
    Metronome audio;
    Music music;
    bool streaming = false;
    Chart chart;
    bool rhythm = true;
    std::vector<Beatmap> songs;
    Beatmap selected;
    size_t selection = 0;
    bool browsing = false;
    bool loadFailed = false;

    bool mapped() const { return streaming && rhythm; }

    void browse()
    {
        music.stop();
        audio.reset(false);
        game.paused = false;
        binding = -1;
        browsing = true;
        loadFailed = false;
    }

    void choose(u32 down)
    {
        if (down & KEY_B) {
            browsing = streaming = false;
            rhythm = true;
            restart();
        } else if (!songs.empty()) {
            if (down & (KEY_DDOWN | KEY_DRIGHT | KEY_DUP | KEY_DLEFT)) {
                bool forward = down & (KEY_DDOWN | KEY_DRIGHT);
                selection = (selection + (forward ? 1 : songs.size() - 1)) % songs.size();
                loadFailed = false;
            } else if (down & KEY_A) {
                loadFailed = !selected.load(songs[selection].path, true);
                if (!loadFailed) {
                    browsing = false;
                    rhythm = streaming = true;
                    restart();
                }
            }
        }
    }
    bool saveFailed = false;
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

    void saveControls()
    {
        mkdir("sdmc:/3ds", 0777);
        mkdir("sdmc:/3ds/circleclick", 0777);
        saveFailed = !controls.save(configPath);
    }

    void restart()
    {
        game = Session(static_cast<u32>(osGetTime()));
        chart = {};
        length = flash = 0;
        audio.reset(rhythm && !streaming);
        if (mapped()) {
            chart.use(selected);
            music.stop();
            music.ogg = extension(selected.audio, ".ogg");
            music.start(audio.available(), selected.audio);
        } else if (streaming)
            music.start(audio.available());
        else
            music.stop();
    }

    bool input()
    {
        hidScanInput();
        u32 down = hidKeysDown();
        if (browsing) {
            choose(down);
            return true;
        }
        if (streaming && !game.paused && (music.error() || (!rhythm && music.finished))) {
            if (down & KEY_A) {
                restart();
                return true;
            }
            if (down & KEY_B) {
                if (mapped()) {
                    browse();
                    return true;
                }
                streaming = false;
                rhythm = true;
                restart();
                return true;
            }
        }
        if (rhythm && chart.finished()) {
            if (mapped() && (down & KEY_B)) {
                browse();
                return true;
            }
            if (down & KEY_A)
                restart();
            return !(down & KEY_B);
        }
        if (down & KEY_START) {
            game.paused = !game.paused;
            if (rhythm && !streaming)
                audio.pause(game.paused);
            if (streaming)
                music.pause(game.paused);
            binding = -1;
            length = 0;
            return true;
        }
        if (game.paused) {
            if (binding >= 0) {
                for (unsigned index = 0; index < Controls::keyCount; ++index) {
                    if ((down & keys[index].mask) && index != controls.buttons[1 - binding]) {
                        controls.buttons[binding] = index;
                        binding = -1;
                        saveControls();
                        break;
                    }
                }
            } else if (down & KEY_TOUCH) {
                browse();
            } else if (down & (KEY_DUP | KEY_DDOWN)) {
                music.stop();
                music.ogg = down & KEY_DDOWN;
                streaming = true;
                rhythm = false;
                restart();
            } else if (down & (KEY_L | KEY_R)) {
                controls.offset = std::clamp(controls.offset + (down & KEY_R ? 5 : -5), -250, 250);
                saveControls();
            } else if (down & (KEY_DLEFT | KEY_DRIGHT)) {
                controls.cycle(down & KEY_DRIGHT);
                flash = 0;
                saveControls();
            } else if (down & KEY_B) {
                return false;
            } else if (controls.mode != Mode::Touch && (down & (KEY_X | KEY_Y))) {
                binding = (down & KEY_X) ? 0 : 1;
            } else if (down & (KEY_A | KEY_SELECT)) {
                if (down & KEY_SELECT) {
                    streaming = false;
                    rhythm = !rhythm;
                }
                restart();
            }
            return true;
        }
        if (down & KEY_SELECT)
            debug = !debug;
        if (streaming) {
            music.update();
            if (mapped() && music.finished)
                chart.update(chart.end, game.cursor, false);
            if (music.error() || music.finished || (mapped() && !music.clock.running))
                return true;
        }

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
        u32 hitMask = keys[controls.buttons[0]].mask | keys[controls.buttons[1]].mask;
        bool pressed = controls.hit(down & KEY_TOUCH, down & hitMask);
        auto result = game.update(touching, touch.px, touch.py, !rhythm && pressed);
        if (rhythm) {
            int elapsed = mapped() ? music.clock.elapsed : audio.milliseconds();
            int adjusted = adjustedTime(elapsed, controls.offset, chart.end);
            int presses = controls.mode == Mode::Touch ? int(pressed) : __builtin_popcount(down & hitMask);
            Grade grade = chart.update(adjusted, game.cursor, presses);
            if (mapped() && chart.finished())
                music.stop();
            if (grade == Grade::Miss)
                result = practice::Result::Miss;
            else if (grade != Grade::None) {
                result = practice::Result::Hit;
            }
        }
        if (flash)
            --flash;
        if (result != practice::Result::None) {
            if (result == practice::Result::Hit && (rhythm || streaming))
                audio.hit();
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

    void approachRing(Point center, float size, u32 color)
    {
        static Point unit[33];
        if (!unit[0].horizontal) {
            for (int index = 0; index <= 32; ++index) {
                float angle = index * (6.2831853f / 32);
                unit[index] = {std::cos(angle), std::sin(angle)};
            }
        }
        for (int index = 0; index < 32; ++index)
            C2D_DrawLine(center.horizontal + size * unit[index].horizontal,
                         center.vertical + size * unit[index].vertical, color,
                         center.horizontal + size * unit[index + 1].horizontal,
                         center.vertical + size * unit[index + 1].vertical, color, 1.5f, 0);
    }

    void notes(bool top)
    {
        for (int index = std::min(chart.next + 15, chart.count - 1); index >= chart.next; --index) {
            int remaining = chart.noteTime(index) - chart.time;
            if (remaining > chart.rules.preempt)
                continue;
            Point center = screen(chart.target(index), top);
            u32 color = index == chart.next ? mint : C2D_Color32(109, 139, 190, 255);
            int number = 1 + index % 4;
            if (mapped()) {
                const Note& note = selected.notes[index];
                Color combo = selected.color(note.color);
                color = C2D_Color32(combo.red, combo.green, combo.blue, 255);
                number = note.number;
            }
            float size = chart.rules.hitRadius * scale;
            float progress = float(std::max(0, remaining)) / chart.rules.preempt;
            float ring = size + (mapped() ? size * 3 : 25.f) * progress;
            if (remaining > 0)
                approachRing(center, ring, color);
            if (mapped() && index == chart.next)
                C2D_DrawCircleSolid(center.horizontal, center.vertical, 0, size + 1, white);
            C2D_DrawCircleSolid(center.horizontal, center.vertical, 0, size, color);
            C2D_DrawCircleSolid(center.horizontal, center.vertical, 0, size - 2, ink);
            char digits[12];
            int length = std::snprintf(digits, sizeof(digits), "%d", number);
            float font = std::min(.62f, size / (12.f * length));
            label(center.horizontal, center.vertical - 16 * font, digits, white, font);
        }
        float middle = top ? 200 : 160;
        if (!mapped() && chart.time < 1000)
            label(middle, 105, "Get ready   /   120 BPM", white, .6f);
        for (const auto& judgment : chart.recent) {
            int age = chart.time - judgment.time;
            if (judgment.grade == Grade::None || age >= 320)
                continue;
            const char* grades[] = {"", "300", "100", "50", "MISS"};
            Point point = screen(judgment.point, top);
            float row = std::clamp(point.vertical - 24 - age * .04f, 2.f, 218.f);
            float center = std::clamp(point.horizontal, middle - 134, middle + 134);
            label(center, row, grades[static_cast<int>(judgment.grade)], judgment.grade == Grade::Miss ? coral : mint);
        }
        if (debug && chart.next > chart.misses()) {
            char timing[48];
            std::snprintf(timing, sizeof(timing), "%+d ms  %s", chart.lastOffset,
                          chart.lastOffset < 0 ? "early" : chart.lastOffset > 0 ? "late" : "on time");
            label(middle, 219, timing, white, .42f);
        }
        C2D_DrawRectSolid(middle - 160, 0, 0, 320.f * chart.time / chart.end, 2, mint);
    }

    void playfield(bool top)
    {
        if (rhythm) {
            notes(top);
            cursor(top);
            return;
        }
        Point target = screen(game.target, top);
        C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, radius * scale, mint);
        C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, radius * scale - 2, panel);
        C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, 5, mint);
        cursor(top);
    }

    const char* modeName() const
    {
        if (controls.mode == Mode::Touch)
            return "Touch";
        return controls.mode == Mode::Tablet ? "Tablet" : "Hybrid";
    }

    void playbackInfo(float middle)
    {
        char message[96];
        int elapsed = music.clock.elapsed;
        std::snprintf(message, sizeof(message), "%s   %02d:%02d.%03d   %u Hz   Gaps: %u",
                      music.ogg ? "Ogg" : "MP3", elapsed / 60000, elapsed / 1000 % 60, elapsed % 1000,
                      music.clock.rate, music.clock.underruns);
        label(middle, 61, music.clock.rate ? message : "Buffering...", mint, .42f);
        int adjusted = std::max(0, elapsed - controls.offset);
        C2D_DrawRectSolid(middle - 120, 82, 0, 240, 2, grid);
        C2D_DrawRectSolid(middle - 120 + (adjusted % 1000) * .24f, 79, 0, 3, 8, white);
    }

    void library()
    {
        if (songs.empty()) {
            label(200, 88, "No playable charts found", coral);
            label(200, 125, "/3ds/circleclick/Songs/", white);
            return;
        }
        const auto& map = songs[selection];
        char line[128];
        std::snprintf(line, sizeof(line), "SONGS     %u / %u", unsigned(selection + 1), unsigned(songs.size()));
        label(200, 16, line, mint);
        label(200, 54, map.title.substr(0, 32).c_str(), white, .61f);
        label(200, 84, map.artist.substr(0, 40).c_str(), white);
        label(200, 118, map.version.substr(0, 34).c_str(), mint, .56f);
        std::snprintf(line, sizeof(line), "%d circles    CS %.1f    AR %.1f    OD %.1f",
                      map.circles, map.size, map.approach, map.difficulty);
        label(200, 157, line, white, .43f);
        if (map.sliders || map.spinners) {
            std::snprintf(line, sizeof(line), "Skipped: %d sliders, %d spinners", map.sliders, map.spinners);
            label(200, 191, line, coral);
        }
    }

    void topScreen()
    {
        C2D_DrawRectSolid(40, 0, 0, 320, 240, panel);
        if (browsing) {
            library();
            return;
        }
        if (streaming && !game.paused && (music.error() || (!rhythm && music.finished))) {
            label(200, 48, music.error() ? "Playback unavailable" : "Track complete", mint, .65f);
            if (music.error())
                label(200, 96, !audio.available() ? "DSP unavailable" :
                      mapped() ? "Check the beatmap audio file" :
                      music.ogg ? "Check /3ds/circleclick/music.ogg" : "Check /3ds/circleclick/music.mp3", white);
            else {
                char summary[80];
                std::snprintf(summary, sizeof(summary), "%.2f seconds   /   %u gaps",
                              music.clock.elapsed / 1000.0, music.clock.underruns);
                label(200, 96, summary, white);
            }
            label(200, 156, mapped() ? "A   Retry     B   Songs" : "A   Retry     B   Rhythm chart", mint);
            return;
        }
        if (rhythm && chart.finished()) {
            char line[96];
            label(200, 15, "RESULTS", mint, .8f);
            std::snprintf(line, sizeof(line), "%d points   /   %.2f%%", chart.score(), chart.accuracy());
            label(200, 65, line, white, .65f);
            std::snprintf(line, sizeof(line), "300: %d    100: %d    50: %d", chart.perfect, chart.good, chart.partial);
            label(200, 110, line, white);
            std::snprintf(line, sizeof(line), "Miss: %d    Best combo: %dx", chart.misses(), chart.best);
            label(200, 142, line, white);
            label(200, 194, mapped() ? "A   Retry      B   Songs" : "A   Retry      B   Exit", mint);
            return;
        }
        if (!game.paused && controls.mode != Mode::Tablet) {
            char summary[80];
            label(200, 26, modeName(), mint, .8f);
            if (streaming && !rhythm)
                playbackInfo(200);
            if (rhythm)
                std::snprintf(summary, sizeof(summary), "%dx    /    %.1f%%", chart.combo, chart.accuracy());
            else
                std::snprintf(summary, sizeof(summary), "%u hits     /     %u misses", game.hits, game.misses);
            label(200, 87, summary, white, .75f);
            if (controls.mode == Mode::Touch)
                label(200, 140, "Tap a target to hit", mint);
            else {
                std::snprintf(summary, sizeof(summary), "Aim and press %s or %s",
                              keys[controls.buttons[0]].name, keys[controls.buttons[1]].name);
                label(200, 140, summary, mint);
            }
            label(200, 205, debug ? stats : "START   Pause      SELECT   Stats", white, .4f);
            return;
        }
        char count[32];
        label(20, 94, rhythm ? "RUN" : "HIT", mint, .38f);
        if (rhythm)
            std::snprintf(count, sizeof(count), "%dx", chart.combo);
        else
            std::snprintf(count, sizeof(count), "%u", game.hits);
        label(20, 111, count, white);
        label(380, 94, rhythm ? "ACC" : "MISS", coral, .38f);
        if (rhythm)
            std::snprintf(count, sizeof(count), "%.0f%%", chart.accuracy());
        else
            std::snprintf(count, sizeof(count), "%u", game.misses);
        label(380, 111, count, white);
        if (game.paused) {
            label(200, 12, "PAUSED", mint, .7f);
            label(200, 57, "START   Resume     /     A   Restart", white);
            label(200, 84, "B   Exit to launcher", white);
            label(200, 116, rhythm ? "SELECT   Free practice" : "SELECT   Rhythm chart", mint);
            label(200, 146, "D-pad Up   MP3   /   Down   Ogg", white);
            char offset[64];
            std::snprintf(offset, sizeof(offset), "L / R   Timing offset: %+d ms", controls.offset);
            label(200, 183, offset, mint);
            return;
        }
        playfield(true);
    }

    void tablet()
    {
        if (browsing) {
            if (songs.empty()) {
                label(160, 106, "B   Practice", mint);
                return;
            }
            const auto& map = songs[selection];
            label(160, 45, map.sliders || map.spinners ? "Circles-only preview" : "Circle chart", mint, .62f);
            label(160, 94, "D-pad   Song / difficulty", white);
            label(160, 134, "A   Play      B   Practice", white);
            if (loadFailed)
                label(160, 181, "Cannot read chart", coral);
            return;
        }
        if (rhythm && chart.finished()) {
            label(160, 104, mapped() ? "A   Retry      B   Songs" : "A   Retry      B   Exit", mint, .6f);
            return;
        }
        char message[80];
        std::snprintf(message, sizeof(message), "1   %s       /       2   %s",
                      keys[controls.buttons[0]].name, keys[controls.buttons[1]].name);
        if (game.paused) {
            if (binding < 0)
                label(160, 184, "Tap screen for songs", mint, .44f);
            label(160, 12, "D-pad Left / Right   Change mode", white, .43f);
            label(160, 35, modeName(), mint, .72f);
            if (saveFailed)
                label(160, 205, "Could not save controls to SD", coral, .42f);
            if (controls.mode == Mode::Touch) {
                label(160, 103, "Tap targets on the lower screen.", white);
                label(160, 133, "Lift between hits.", white);
                return;
            }
            label(160, 79, message, white, .65f);
            if (binding < 0) {
                label(160, 128, "X   Change 1       Y   Change 2", white);
            } else {
                label(160, 128, binding ? "Press an unused button for 2" : "Press an unused button for 1", mint);
            }
            label(160, 165, "L / R / D-pad / A / B / X / Y", white, .4f);
            return;
        }
        if (controls.mode != Mode::Tablet) {
            C2D_DrawRectSolid(0, 0, 0, 320, 240, panel);
            playfield(false);
            return;
        }
        for (int column = 0; column < 320; column += 20)
            C2D_DrawRectSolid(column, 0, 0, 1, 240, grid);
        for (int row = 0; row < 240; row += 20)
            C2D_DrawRectSolid(0, row, 0, 320, 1, grid);
        label(160, 6, debug ? stats : message, mint, .4f);
        if (streaming && !rhythm)
            playbackInfo(160);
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
    view.controls.load(configPath);
    if (!view.buffer)
        return;
    view.songs = scanSongs("sdmc:/3ds/circleclick/Songs");
    if (view.songs.empty())
        view.restart();
    else
        view.browse();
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
        if (view.rhythm && !view.audio.available() && !view.chart.finished())
            view.label(160, 190, "Silent mode: DSP unavailable", coral, .4f);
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
