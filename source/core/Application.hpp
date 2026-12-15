#pragma once

#include "audio/Audio.hpp"
#include "core/Menu.hpp"
#include "audio/Music.hpp"
#include "gameplay/Chart.hpp"
#include "input/Controls.hpp"
#include <citro3d.h>

namespace practice {

struct Application {
    Point cursor{256, 192};
    bool paused = false;
    Controls controls;
    Audio audio;
    Music music;
    Chart chart;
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
    Grade feedback = Grade::None;

    void run(C3D_RenderTarget* top, C3D_RenderTarget* bottom);
    bool menuPlaying() const { return !controls.menuMusicPaused && music.clock.running && !music.error(); }

private:
    void browse(Page page = Page::Library);
    bool choose(u32 down);
    void updateMenuMusic();
    void saveControls();
    void restart();
    bool input();
};

}
