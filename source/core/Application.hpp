#pragma once

#include "audio/Metronome.hpp"
#include "core/Menu.hpp"
#include "audio/Music.hpp"
#include "gameplay/Chart.hpp"
#include "gameplay/Practice.hpp"
#include "input/Controls.hpp"
#include <citro3d.h>

namespace practice {

struct Application {
    Session game{static_cast<u32>(osGetTime())};
    Controls controls;
    Metronome audio;
    Music music;
    bool streaming = false;
    Chart chart;
    bool rhythm = true;
    std::vector<Beatmap> songs;
    Beatmap selected;
    Menu menu;
    bool waitForLift = false;
    int menuSong = -1;
    int musicDelay = 0;
    bool previewing = false;
    bool loadFailed = false;
    bool saveFailed = false;
    int binding = -1;
    bool debug = false;
    Point trail[8]{};
    int length = 0;
    int flash = 0;
    Result feedback = Result::None;

    void run(C3D_RenderTarget* top, C3D_RenderTarget* bottom);
    bool menuPlaying() const { return !controls.menuMusicPaused && music.clock.running && !music.error(); }
    bool mapped() const { return streaming && rhythm; }

private:
    void browse(Page page = Page::Library);
    bool choose(u32 down);
    void updateMenuMusic();
    void saveControls();
    void restart();
    bool input();
};

}
