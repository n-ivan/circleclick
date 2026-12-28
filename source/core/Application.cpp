#include "core/Application.hpp"
#include "core/ModsMenu.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "graphics/Renderer.hpp"
#include "input/Keys.hpp"
#include "storage/Skins.hpp"
#include <chrono>

namespace practice {

namespace {
std::uint64_t monotonicMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
}

void Application::browse(Page page)
{
    menuMusic.stop(music);
    audio.unload();
    binding = -1;
    menu.show(page);
    if (page == Page::Library)
        menu.refresh(songs, profile);
    waitForLift = hidKeysHeld() & KEY_TOUCH;
    loadFailed = false;
}

void Application::updateMenuMusic()
{
    if (!audio.available() || console.pending() || menu.page == Page::Hidden ||
        menu.page == Page::Storage || menu.paused() || removingSkin)
        return;
    menuMusic.update(menu, songs, controls.menuMusicPaused, music);
    if (!controls.menuMusicPaused)
        music.update();
}

void Application::bindKey(u32 down, bool flick)
{
    if (down & KEY_START) {
        binding = -1;
        audio.menu(Sound::Back);
        return;
    }
    for (unsigned index = 0; index < Controls::keyCount; ++index) {
        bool pressed = index == Controls::circlePad ? flick : (down & keys[index].mask) != 0;
        if (pressed && index != controls.buttons[1 - binding]) {
            controls.buttons[binding] = index;
            binding = -1;
            audio.menu(Sound::Confirm);
            saveControls();
            break;
        }
    }
}

void Application::calibrate(u32 down)
{
    bool cancel = down & (KEY_B | KEY_START);
    bool accept = down & KEY_A;
    if (down & KEY_TOUCH) {
        touchPosition touch{};
        hidTouchRead(&touch);
        cancel = touch.py >= Menu::settingsBack;
        accept = !cancel;
    }
    if (cancel || (accept && calibration.ready())) {
        if (!cancel) {
            controls.offset = calibration.offset;
            saveControls();
        }
        calibration.active = false;
        audio.menu(cancel ? Sound::Back : Sound::Confirm);
        music.pause(menu.paused() || controls.menuMusicPaused);
        waitForLift = hidKeysHeld() & KEY_TOUCH;
        return;
    }
    if (calibration.update(monotonicMs(), accept || (down & (KEY_L | KEY_R))))
        audio.hit();
}

bool Application::pauseShortcut(u32 down)
{
    if (down & KEY_START) {
        binding = -1;
        menu.startResume(monotonicMs());
        audio.menu(Sound::Confirm);
    } else if (down & (KEY_L | KEY_R)) {
        controls.offset = std::clamp(controls.offset + (down & KEY_R ? 5 : -5), -250, 250);
        audio.menu(Sound::Move);
        saveControls();
    } else if (controls.mode != Mode::Touch && (down & (KEY_X | KEY_Y))) {
        binding = (down & KEY_X) ? 0 : 1;
        audio.menu(Sound::Confirm);
    } else {
        return false;
    }
    return true;
}

bool Application::choose(u32 down, Renderer& renderer)
{
    menu.tick();
    bool touching = hidKeysHeld() & KEY_TOUCH;
    if (!touching)
        waitForLift = false;
    touchPosition touch{};
    if (touching)
        hidTouchRead(&touch);
    Button button = Button::None;
    if (down & KEY_B) button = Button::Back;
    else if (down & KEY_A) button = Button::Confirm;
    else if (down & KEY_X) button = Button::Toggle;
    else if (down & KEY_L) button = Button::Previous;
    else if (down & KEY_R) button = Button::Next;
    else if (down & KEY_Y) button = Button::Favourite;
    else if (down & KEY_SELECT) button = Button::Filter;
    else if (down & KEY_DUP) button = Button::Up;
    else if (down & KEY_DDOWN) button = Button::Down;
    else if (down & KEY_DLEFT) button = Button::Left;
    else if (down & KEY_DRIGHT) button = Button::Right;
    if (playerPanel != PlayerPanel::Closed) {
        playerInput(button, (down & KEY_TOUCH) && !waitForLift, touch.px, touch.py);
        waitForLift = touching;
        updateMenuMusic();
        return true;
    }
    if (imports.active()) {
        if (imports.update(button, (down & KEY_TOUCH) && !waitForLift, touch.px, touch.py))
            finishImport(renderer);
        waitForLift = touching;
        return true;
    }
    if (skinMenu.active()) {
        chooseSkin(button, (down & KEY_TOUCH) && !waitForLift, touch.px, touch.py);
        waitForLift = touching;
        updateMenuMusic();
        return true;
    }
    int previous = menu.selected();
    Page page = menu.page;
    bool wasProgression = menu.progression();
    int progressionTab = menu.progressionTab, progressionRow = menu.progressionRow;
    Action progressionConfirmation = menu.progressionConfirmation;
    bool accepting = menu.progressionAccepting;
    int focus = menu.focus, tab = menu.tab, expanded = menu.expanded;
    bool difficulty = menu.onDifficulty;
    bool choosing = menu.choosingFilter;
    int filterRow = menu.filterRow;
    Action action;
    if (menu.page == Page::Storage) {
        if (button != Button::None) {
            storage.view.cancelTouch();
            waitForLift = touching;
        }
        action = button == Button::None ? storage.view.touch(storage.files, touching && !waitForLift, touch.px, touch.py)
                                        : storage.view.press(storage.files, button);
    } else {
        action = button == Button::None ? menu.touch(touching && !waitForLift, touch.px, touch.py)
                                        : menu.press(button);
    }
    if (button != Button::None && (page == Page::Mods || menu.page == Page::Mods || wasProgression || menu.progression() || choosing || menu.choosingFilter))
        waitForLift = touching;
    if (menu.page != page || menu.progressionTab != progressionTab || menu.progressionRow != progressionRow)
        progressionMessage = nullptr;
    if (page == Page::Library && menu.page == Page::Records) {
        int selectedChart = menu.selected();
        leaderboard.clear();
        if (selectedChart >= 0)
            leaderboard = players.leaderboard(songs[selectedChart].path);
    }
    if (wasProgression && menu.page == Page::Library)
        menu.refresh(songs, profile);
    if (action != Action::MusicVolume && action != Action::HitVolume && action != Action::UiVolume &&
        action != Action::Dim) {
        bool cancelled = progressionConfirmation != Action::None && menu.progressionConfirmation == Action::None &&
                         action == Action::None;
        if (action == Action::Songs || button == Button::Back || cancelled ||
            (page == Page::Mods && menu.page == Page::Library) ||
            (page != menu.page && (menu.page == Page::Home || menu.page == Page::Pause)))
            audio.menu(Sound::Back);
        else if (action != Action::None || page != menu.page || choosing != menu.choosingFilter ||
                 (progressionConfirmation == Action::None && menu.progressionConfirmation != Action::None))
            audio.menu(Sound::Confirm);
        else if (focus != menu.focus || tab != menu.tab || expanded != menu.expanded ||
                 difficulty != menu.onDifficulty || previous != menu.selected() ||
                 progressionTab != menu.progressionTab || progressionRow != menu.progressionRow ||
                 filterRow != menu.filterRow ||
                 (menu.progressionConfirmation != Action::None && accepting != menu.progressionAccepting))
            audio.menu(Sound::Move);
    }
    if (menu.selected() != previous || menu.page != Page::Library)
        loadFailed = false;
    switch (action) {
    case Action::SwitchPlayer:
        menu.cancelTouch();
        playerPanel = PlayerPanel::Choose;
        playerRow = 0;
        waitForLift = touching;
        break;
    case Action::OpenStorage:
        if (player.guest) {
            playerError = "Storage is unavailable in Guest mode.";
            playerPanel = PlayerPanel::Error;
            waitForLift = touching;
            break;
        }
        if (menu.page == Page::Settings && !menu.paused()) {
            openStorage(renderer);
            waitForLift = touching;
        }
        break;
    case Action::CloseStorage:
        menu.leaveStorage(storage.view.leaveTab);
        storage.close();
        break;
    case Action::Import:
        createAppDirectory();
        storage.message = nullptr;
        imports.open();
        waitForLift = touching;
        break;
    case Action::StopWireless:
        wireless.requestStop();
        break;
    case Action::StartWireless:
    case Action::StorageBudget:
    case Action::ManageBeatmaps:
    case Action::CleanCache:
    case Action::ClearCache:
    case Action::ResetSettings:
    case Action::ResetScores:
    case Action::ResetAppData:
    case Action::DeleteChart:
    case Action::DeleteFolder:
        if (menu.page == Page::Storage)
            storage.request(action);
        break;
    case Action::BindFirst:
    case Action::BindSecond:
        binding = action == Action::BindFirst ? 0 : 1;
        break;
    case Action::Calibrate:
        music.pause(true);
        calibration.start(monotonicMs());
        return true;
    case Action::Resume:
        menu.startResume(monotonicMs());
        break;
    case Action::Restart:
        restart();
        break;
    case Action::Songs:
        browse();
        break;
    case Action::Exit:
        return false;
    case Action::Play:
        menuMusic.stop(music);
        loadFailed = !selected.load(songs[menu.selected()].path, true);
        if (!loadFailed) {
            loading = true;
            return true;
        }
        break;
    case Action::Search: {
        SwkbdState keyboard;
        swkbdInit(&keyboard, SWKBD_TYPE_NORMAL, 2, 48);
        swkbdSetValidation(&keyboard, SWKBD_ANYTHING, 0, 0);
        swkbdSetHintText(&keyboard, "Title, artist, mapper or difficulty");
        swkbdSetInitialText(&keyboard, menu.query.c_str());
        char query[193]{};
        music.pause(true);
        auto answer = swkbdInputText(&keyboard, query, sizeof(query));
        if (!console.pending())
            music.pause(controls.menuMusicPaused);
        waitForLift = true;
        if (answer == SWKBD_BUTTON_CONFIRM) {
            menu.query = query;
            menu.refresh(songs, profile);
        }
        break;
    }
    case Action::Filter:
        menu.refresh(songs, profile);
        break;
    case Action::ToggleFavourite:
        menu.toggleFavourite(songs, profile);
        saveProfile();
        break;
    case Action::NewCollection:
    case Action::OpenCollection:
    case Action::BrowseCollection:
    case Action::ToggleCollectionSong:
    case Action::RenameCollection:
    case Action::DeleteCollection:
    case Action::RemoveCollectionSong:
        editProgression(action);
        break;
    case Action::Reset:
        menu.query.clear();
        menu.collectionFilter.clear();
        menu.filter = Filter::All;
        menu.refresh(songs, profile);
        break;
    case Action::Mode:
        controls.cycle(menu.direction > 0);
        flash = 0;
        saveControls();
        break;
    case Action::Offset:
        controls.offset = std::clamp(controls.offset + menu.direction * 5, -250, 250);
        saveControls();
        break;
    case Action::NoFail:
        controls.setMods(toggleMod(controls.activeMods(), Mod::NoFail));
        saveControls();
        break;
    case Action::ToggleMod:
    case Action::ClearMods: {
        unsigned current = controls.activeMods();
        unsigned selected = action == Action::ClearMods ? 0 : toggleMod(current, ModsMenu::choices[menu.focus].mod);
        if (selected != current && controls.setMods(selected))
            saveControls();
        break;
    }
    case Action::Performance:
        controls.performance = !controls.performance;
        saveControls();
        break;
    case Action::MusicVolume:
    case Action::HitVolume:
    case Action::UiVolume:
    case Action::Dim: {
        int& value = action == Action::Dim ? controls.backgroundDim :
                     action == Action::MusicVolume ? controls.musicVolume :
                     action == Action::HitVolume ? controls.hitVolume : controls.uiVolume;
        int step = action == Action::Dim ? 10 : 5;
        int updated = menu.sliderValue >= 0 ? menu.sliderValue : std::clamp(value + menu.direction * step, 0, 100);
        if (value == updated)
            break;
        value = updated;
        if (action == Action::MusicVolume)
            music.volume(value);
        if (action == Action::HitVolume) {
            audio.volume(value);
            audio.hit();
        }
        if (action == Action::UiVolume) {
            audio.uiVolume(value);
            audio.menu(Sound::Move);
        }
        sliderDirty = true;
        break;
    }
    case Action::ChooseSkin:
        skinMenu.open(controls.skin);
        skinScan.start();
        waitForLift = touching;
        break;
    case Action::ToggleMusic:
        controls.menuMusicPaused = !controls.menuMusicPaused;
        music.pause(controls.menuMusicPaused);
        saveControls();
        break;
    case Action::None:
        break;
    }
    updateProgressionRows();
    if (!touching)
        flushControlSlider();
    updateMenuMusic();
    return true;
}

void Application::chooseSkin(Button button, bool tapped, int x, int y)
{
    if (removingSkin)
        return;
    switch (tapped ? skinMenu.tap(x, y) : skinMenu.press(button)) {
    case SkinMenu::Event::None:
        break;
    case SkinMenu::Event::Moved:
        audio.menu(Sound::Move);
        break;
    case SkinMenu::Event::Use:
        controls.skin = skinMenu.focused();
        saveControls();
        skinMenu.message = saveFailed ? "Settings not saved" : player.guest ? "On until you leave Guest" : "Skin saved";
        audio.menu(Sound::Confirm);
        break;
    case SkinMenu::Event::Remove:
        // Deleting blocks the SD card, so let the music stop first.
        removingSkin = true;
        skinMenu.message = "Deleting...";
        audio.menu(Sound::Confirm);
        menuMusic.stop(music);
        break;
    case SkinMenu::Event::Closed:
        skinScan.stop();
        audio.menu(Sound::Back);
        break;
    }
}

void Application::removeSkin(Renderer& renderer)
{
    removingSkin = false;
    renderer.suspendSkin();
    skinScan.stop();
    const auto name = skinMenu.focused();
    const bool removed = storage.files.removeSkin(name);
    if (removed && name == controls.skin) {
        controls.skin.clear();
        saveControls();
    }
    if (removed)
        skinMenu.dropFocused();
    skinScan.start();
    skinMenu.message = removed ? "Skin deleted" : "Delete incomplete. Check the SD card.";
    renderer.reloadSkin();
}

void Application::forgetMissingSkin(const Renderer& renderer)
{
    if (!renderer.skinMissing())
        return;
    controls.skin.clear();
    saveControls();
    if (skinMenu.active())
        skinMenu.message = "Skin can't be used";
}

void Application::refreshLibrary()
{
    menuMusic.stop(music);
    songs = scanSongs(paths::songs.c_str());
    showLibrary();
}

void Application::showLibrary()
{
    menu.group(songs);
    menu.refresh(songs, profile);
    loadFailed = false;
}

void Application::saveControls()
{
    if (player.guest)
        return;
    createAppDirectory();
    saveFailed = !saveSettings(controls, configPath);
}

void Application::saveProfile()
{
    if (player.guest)
        return;
    createAppDirectory();
    profileSaveFailed = profileInvalid || !profile.save(profilePath);
}

void Application::finishPlay()
{
    music.tryStop();
    comparison = profile.comparison(selected.path, chart);
    if (comparison.tracked) {
        unsigned elapsed = unsigned(std::max(0, playedBeforeSkip)) + unsigned(std::max(0, music.clock.played()));
        profile.finish(selected.path, chart, elapsed, selected.title + " / " + selected.version);
        saveProfile();
    }
    waitForLift = hidKeysHeld() & KEY_TOUCH;
}

int Application::videoTime() const
{
    // Starting music at the skip target resets its clock. Until the decoder gets there,
    // zero would discard the buffered frames and load the opening of the movie.
    return introSeeking ? videoSeek : music.clock.elapsed;
}

int Application::introSkipTarget() const
{
    return !introSkipped && music.clock.running ? chart.skipTarget() : 0;
}

void Application::restart()
{
    restarting = !music.tryStop();
    if (restarting)
        return;
    menuMusic = {};
    cursor = {256, 192};
    menu.show(Page::Hidden);
    introSkipped = introSeeking = false;
    seekAt = playedBeforeSkip = 0;
    waitForLift = hidKeysHeld() & KEY_TOUCH;
    length = flash = 0;
    audio.clear();
    chart.use(selected, controls.activeMods());
    chart.sound = &audio;
    music.ogg = extension(selected.audio, ".ogg");
    music.start(audio.available(), selected.audio, false, -1, modRate(chart.activeMods));
}

bool Application::input(Renderer& renderer)
{
    hidScanInput();
    u32 down = hidKeysDown();
    u32 heldKeys = hidKeysHeld();
    circlePosition pad{};
    hidCircleRead(&pad);
    bool padBound = controls.mode != Mode::Touch &&
                    (controls.buttons[0] == Controls::circlePad || controls.buttons[1] == Controls::circlePad);
    bool playing = menu.page == Page::Hidden && !loading && !restarting && !seekAt &&
                   music.clock.running && !music.error() && !chart.finished();
    bool flick = padHit.update(pad.dx, pad.dy, binding >= 0 || (padBound && playing));
    if (!console.acceptInput(heldKeys != 0)) {
        if (!(heldKeys & KEY_TOUCH))
            waitForLift = false;
        updateMenuMusic();
        return true;
    }
    if (restarting) {
        restart();
        if (!restarting && std::exchange(pauseAfterRestart, false) && !music.error())
            pausePlay();
        return true;
    }
    if (calibration.active) {
        calibrate(down);
        return true;
    }
    if (binding >= 0) {
        menuPad.update(pad.dx, pad.dy, false, false);
        bindKey(down, flick);
        return true;
    }
    if (menu.page == Page::Countdown) {
        if (down & (KEY_START | KEY_B)) {
            menu.show(Page::Pause);
            audio.menu(Sound::Back);
            waitForLift = hidKeysHeld() & KEY_TOUCH;
        } else if (menu.updateResume(monotonicMs())) {
            music.pause(false);
        }
        return true;
    }
    bool navigating = menu.page != Page::Hidden && !loading;
    bool repeat = menu.page == Page::Library || skinMenu.active() || menu.progression() || (menu.page == Page::Storage && storage.view.browsing()) || menu.adjustable();
    constexpr u32 padKeys = KEY_CPAD_LEFT | KEY_CPAD_RIGHT | KEY_CPAD_UP | KEY_CPAD_DOWN |
                            KEY_CSTICK_LEFT | KEY_CSTICK_RIGHT | KEY_CSTICK_UP | KEY_CSTICK_DOWN;
    bool otherInput = (down & ~padKeys) || (heldKeys & KEY_TOUCH);
    int cHorizontal = (heldKeys & KEY_CSTICK_RIGHT ? 100 : 0) - (heldKeys & KEY_CSTICK_LEFT ? 100 : 0);
    int cVertical = (heldKeys & KEY_CSTICK_UP ? 100 : 0) - (heldKeys & KEY_CSTICK_DOWN ? 100 : 0);
    switch (menuPad.updateSticks(pad.dx, pad.dy, cHorizontal, cVertical, navigating && !otherInput, repeat)) {
    case Button::Up: down |= KEY_DUP; break;
    case Button::Down: down |= KEY_DDOWN; break;
    case Button::Left: down |= KEY_DLEFT; break;
    case Button::Right: down |= KEY_DRIGHT; break;
    default: break;
    }
    if (loading) {
        touchPosition touch{};
        if (down & KEY_TOUCH)
            hidTouchRead(&touch);
        if ((down & KEY_B) || ((down & KEY_TOUCH) && touch.px < LibraryCards::backWidth && touch.py < LibraryCards::top))
            loading = false;
        return true;
    }
    if (menu.page == Page::Pause && pauseShortcut(down))
        return true;
    if (menu.page != Page::Hidden)
        return choose(down, renderer);
    if (seekAt) {
        if (music.tryStop()) {
            music.start(audio.available(), selected.audio, false, seekAt, modRate(chart.activeMods));
            seekAt = 0;
        }
        return true;
    }
    if (music.error() || chart.finished()) {
        if (!(hidKeysHeld() & KEY_TOUCH))
            waitForLift = false;
        touchPosition touch{};
        if (!waitForLift && (down & KEY_TOUCH))
            hidTouchRead(&touch);
        bool buttons = touch.py >= 187 && touch.py < 232;
        if ((down & KEY_B) || (buttons && touch.px >= 10 && touch.px < 155)) {
            browse();
            audio.menu(Sound::Back);
            return true;
        }
        if ((down & KEY_A) || (buttons && touch.px >= 165 && touch.px < 310)) {
            restart();
            audio.menu(Sound::Confirm);
        }
        return true;
    }
    if (down & KEY_START) {
        pausePlay();
        audio.menu(Sound::Confirm);
        waitForLift = heldKeys & KEY_TOUCH;
        return true;
    }
    music.update();
    if (music.clock.running || music.error() || music.finished)
        introSeeking = false;
    int skipTarget = introSkipTarget();
    bool skipTap = false;
    if (skipTarget && (down & KEY_TOUCH)) {
        touchPosition touch{};
        hidTouchRead(&touch);
        skipTap = touch.px >= Chart::skipLeft && touch.py >= Chart::skipTop;
    }
    if (skipTarget && ((down & KEY_SELECT) || skipTap)) {
        introSkipped = introSeeking = true;
        playedBeforeSkip = music.clock.played();
        seekAt = skipTarget + music.clock.songDuration(controls.offset);
        // The restarted clock rounds down, so it can begin one millisecond early.
        videoSeek = std::max(0, seekAt - 1);
        waitForLift = hidKeysHeld() & KEY_TOUCH;
        chart.interruptInput();
        length = 0;
        return true;
    }
    if (down & KEY_SELECT)
        debug = !debug;

    if (music.finished && !music.error()) {
        chart.update(chart.end, cursor, 0);
        finishPlay();
    }
    if (music.error() || music.finished || !music.clock.running)
        return true;

    if (!(heldKeys & KEY_TOUCH))
        waitForLift = false;
    int adjusted = adjustedTime(music.clock.elapsed, music.clock.songDuration(controls.offset), chart.end);
    bool automatic = chart.activeMods & Mod::Autoplay;
    bool touching = !automatic && !waitForLift && (heldKeys & KEY_TOUCH);
    Point aim = cursor;
    Grade grade;
    if (automatic) {
        grade = chart.update(adjusted, cursor, 0);
        aim = chart.autoplayCursor();
    } else {
        if (touching) {
            touchPosition touch{};
            hidTouchRead(&touch);
            aim = fromTouch(touch.px, touch.py);
        }
        u32 hitMask = keys[controls.buttons[0]].mask | keys[controls.buttons[1]].mask;
        int presses = controls.mode == Mode::Touch ? int(touching && (down & KEY_TOUCH)) :
                      __builtin_popcount(down & hitMask) + int(flick);
        bool held = controls.hit(touching, (heldKeys & hitMask) != 0 || padHit.held());
        grade = chart.update(adjusted, aim, presses, held, touching);
    }
    if (touching || automatic) {
        length = std::min(length + 1, 8);
        for (int index = length - 1; index > 0; --index)
            trail[index] = trail[index - 1];
        trail[0] = length == 1 ? aim : cursor;
        cursor = aim;
    } else {
        length = 0;
    }
    if (chart.finished())
        finishPlay();
    if (flash)
        --flash;
    if (grade != Grade::None) {
        feedback = grade;
        flash = 9;
    }
    return true;
}

void Application::run(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    createAppDirectory();
    storage.files.removeInterruptedImports();
    Player remembered = players.last();
    if (remembered.id.empty()) {
        remembered.guest = true;
        remembered.name = "Guest";
    }
    loadPlayer(remembered);
    refreshLibrary();
    Renderer renderer(*this);
    if (!renderer.ready())
        return;
    const bool batteryService = R_SUCCEEDED(ptmuInit());
    aptHookCookie lifecycleHook{};
    // APT runs these hooks on the app thread before handing off DSP and GPU rights.
    aptHook(&lifecycleHook, [](APT_HookType hook, void* context) {
        if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP)
            static_cast<Application*>(context)->interruptConsole();
    }, this);
    bool firstLaunch = player.guest;
    while (aptMainLoop()) {
        bool returning = restoreConsole();
        if (returning)
            renderer.resetTiming();
        if (batteryService)
            pollBattery(monotonicMs(), returning);
        serviceStorage(renderer);
        if (removingSkin && music.tryStop())
            removeSkin(renderer);
        if (auto skins = skinScan.take())
            skinMenu.fill(std::move(*skins));
        if (!storage.busy() && !input(renderer))
            break;
        if (console.pending())
            continue;
        if (menu.page != Page::Storage) {
            renderer.updateBackgrounds();
            renderer.updateSkin();
            forgetMissingSkin(renderer);
        }
        if (loading && music.tryStop() && renderer.artworkSettled() && renderer.skinSettled()) {
            loading = false;
            audio.prepare(selected);
            restart();
        }
        if (C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) {
            renderer.draw(top, bottom);
            C3D_FrameEnd(0);
            if (std::exchange(firstLaunch, false))
                chooseMii();
        }
    }
    aptUnhook(&lifecycleHook);
    wireless.requestStop();
    flushControlSlider();
    wireless.close();
    if (batteryService)
        ptmuExit();
}

}
