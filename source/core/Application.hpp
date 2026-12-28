#pragma once

#include "audio/Audio.hpp"
#include "core/ConsoleState.hpp"
#include "core/Menu.hpp"
#include "storage/Profile.hpp"
#include "storage/Players.hpp"
#include "storage/Paths.hpp"
#include "core/StorageController.hpp"
#include "core/WirelessMode.hpp"
#include "core/ImportMenu.hpp"
#include "core/SkinMenu.hpp"
#include "core/SkinScan.hpp"
#include "audio/Music.hpp"
#include "gameplay/Chart.hpp"
#include "input/Controls.hpp"
#include "input/Calibration.hpp"
#include "input/MenuPad.hpp"
#include <citro3d.h>

namespace practice {

class Renderer;

void createAppDirectory();

struct Application {
    Point cursor{256, 192};
    Controls controls;
    Audio audio;
    Music music;
    Chart chart;
    std::vector<Beatmap> songs;
    Beatmap selected;
    Menu menu;
    Profile profile;
    Player player;
    std::vector<PlayerScore> leaderboard;
    enum class PlayerPanel { Closed, Choose, Error };
    PlayerPanel playerPanel = PlayerPanel::Closed;
    int playerRow = 0;
    const char* playerError = nullptr;
    StorageController storage{paths::root};
    WirelessMode wireless;
    ImportMenu imports;
    SkinMenu skinMenu;
    SkinScan skinScan;
    PlayComparison comparison;
    const char* progressionMessage = nullptr;
    bool profileInvalid = false;
    bool profileSaveFailed = false;
    bool waitForLift = false;
    MenuMusic menuMusic;
    bool loading = false;
    bool loadFailed = false;
    bool saveFailed = false;
    int binding = -1;
    Calibration calibration;
    bool debug = false;
    Point trail[8]{};
    int length = 0;
    int flash = 0;
    Grade feedback = Grade::None;

    void run(C3D_RenderTarget* top, C3D_RenderTarget* bottom);
    void refreshLibrary();
    const Record& libraryRecord() const;
    const std::vector<std::string>& collectionSongs() const;
    int introSkipTarget() const;
    int videoTime() const;
    bool seekingIntro() const { return introSeeking; }
    BatteryWarning batteryWarning() const { return battery.current(); }
    bool menuPlaying() const { return !calibration.active && !controls.menuMusicPaused && music.clock.running && !music.error(); }

private:
    class StorageAccess;
    Players players{paths::root};
    std::string profilePath, configPath;
    void loadPlayer(const Player& next);
    void switchPlayer(const Player& next);
    void chooseMii();
    void playerInput(Button button, bool tapped, int x, int y);
    MenuPad menuPad;
    PadHit padHit;
    ConsoleLifecycle console;
    BatteryMonitor battery;
    bool pauseAfterRestart = false;
    bool sliderDirty = false;
    bool restarting = false;
    bool introSkipped = false, introSeeking = false;
    int seekAt = 0, videoSeek = 0, playedBeforeSkip = 0;
    void calibrate(u32 down);
    void bindKey(u32 down, bool flick);
    void browse(Page page = Page::Library);
    bool choose(u32 down, Renderer& renderer);
    void serviceStorage(Renderer& renderer);
    void openStorage(Renderer& renderer);
    void finishImport(Renderer& renderer);
    void showLibrary();
    bool pauseShortcut(u32 down);
    void chooseSkin(Button button, bool tapped, int x, int y);
    void removeSkin(Renderer& renderer);
    // Settings must never name a skin the game isn't showing.
    void forgetMissingSkin(const Renderer& renderer);
    bool removingSkin = false;
    void pausePlay(bool includeMenuSound = false);
    void interruptConsole();
    bool restoreConsole();
    void pollBattery(std::uint64_t now, bool returning);
    void flushControlSlider();
    void updateMenuMusic();
    void saveControls();
    void saveProfile();
    void finishPlay();
    void updateProgressionRows();
    void editProgression(Action action);
    void restart();
    bool input(Renderer& renderer);
};

}
