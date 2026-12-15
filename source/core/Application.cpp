#include "core/Application.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "graphics/Renderer.hpp"
#include "input/Keys.hpp"
#include <sys/stat.h>

namespace practice {

namespace {
constexpr char configPath[] = "sdmc:/3ds/circleclick/controls.cfg";
}

void Application::browse()
{
    music.stop();
    audio.reset(false);
    game.paused = false;
    binding = -1;
    browsing = true;
    loadFailed = false;
}

void Application::choose(u32 down)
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
        } else if (down & KEY_X) {
            controls.noFail = !controls.noFail;
            saveControls();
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

void Application::saveControls()
{
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/circleclick", 0777);
    saveFailed = !controls.save(configPath);
}

void Application::restart()
{
    game = Session(static_cast<u32>(osGetTime()));
    chart = {};
    length = flash = 0;
    audio.reset(rhythm && !streaming);
    if (mapped()) {
        chart.use(selected);
        chart.noFail = controls.noFail;
        music.stop();
        music.ogg = extension(selected.audio, ".ogg");
        music.start(audio.available(), selected.audio);
    } else if (streaming)
        music.start(audio.available());
    else
        music.stop();
}

bool Application::input()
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
        chart.spinner.tracking = false;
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
        bool held = controls.mode == Mode::Touch ? touching : (hidKeysHeld() & hitMask) != 0;
        Grade grade = chart.update(adjusted, game.cursor, presses, held, touching);
        if (chart.checkpoint && grade == Grade::None)
            audio.hit();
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
        feedback = result;
        flash = 9;
    }
    return true;
}

void Application::run(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    controls.load(configPath);
    songs = scanSongs("sdmc:/3ds/circleclick/Songs");
    Renderer renderer(*this);
    if (!renderer.ready())
        return;
    if (songs.empty())
        restart();
    else
        browse();
    while (aptMainLoop()) {
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        if (!input()) {
            C3D_FrameEnd(0);
            break;
        }
        renderer.draw(top, bottom);
        C3D_FrameEnd(0);
    }
}

}
