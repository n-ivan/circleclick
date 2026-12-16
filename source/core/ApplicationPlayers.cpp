#include "core/Application.hpp"
#include <cstdio>

namespace practice {

void Application::loadPlayer(const Player& next)
{
    player = next;
    profile = {};
    controls = {};
    comparison = {};
    profileInvalid = profileSaveFailed = saveFailed = debug = false;
    profilePath.clear();
    configPath.clear();
    if (!player.guest) {
        const auto directory = players.directory(player);
        profilePath = directory + "/profile";
        configPath = directory + "/controls.cfg";
        profileInvalid = !profile.load(profilePath);
        loadSettings(controls, configPath);
    }
    audio.volume(controls.hitVolume);
    audio.uiVolume(controls.uiVolume);
    music.volume(controls.musicVolume);
}

void Application::switchPlayer(const Player& next)
{
    if (!next.guest && !players.select(next)) {
        playerPanel = PlayerPanel::Error;
        playerError = "Could not save player. Check the SD card.";
        return;
    }
    playerPanel = PlayerPanel::Closed;
    if (!next.guest && next.id == player.id) {
        player = next;
        return;
    }
    menuMusic.stop(music);
    loadPlayer(next);
    const bool fromLauncher = menu.fromLauncher;
    menu = {};
    menu.fromLauncher = fromLauncher;
    menu.group(songs);
    menu.refresh(songs, profile);
}

void Application::chooseMii()
{
    MiiSelectorConf config{};
    miiSelectorInit(&config);
    miiSelectorSetTitle(&config, "CircleClick - Choose a player");
    miiSelectorSetOptions(&config, MIISELECTOR_CANCEL | MIISELECTOR_GUESTS);
    MiiSelectorReturn result{};
    menuMusic.stop(music);
    miiSelectorLaunch(&config, &result);
    menu.cancelTouch();
    menuPad = {};
    waitForLift = true;
    playerPanel = PlayerPanel::Closed;
    if (result.no_mii_selected)
        return;

    Player next;
    char name[64]{};
    miiSelectorReturnGetName(&result, name, sizeof(name));
    next.guest = result.guest_mii_was_selected;
    next.name = name[0] ? name : (next.guest ? "Guest" : "Mii");
    const auto& mii = result.mii;
    if (!next.guest) {
        if (!mii.mii_id || !miiSelectorChecksumIsValid(&result)) {
            playerPanel = PlayerPanel::Error;
            playerError = "Mii unavailable. Try again or play as Guest.";
            return;
        }
        char id[25];
        std::snprintf(id, sizeof(id), "%016llx%08x", (unsigned long long)mii.system_id, unsigned(mii.mii_id));
        next.id = id;
    }
    switchPlayer(next);
}

void Application::playerInput(Button button, bool tapped, int x, int y)
{
    if (playerPanel == PlayerPanel::Error) {
        if (button == Button::Back || button == Button::Confirm || tapped)
            playerPanel = PlayerPanel::Closed;
        return;
    }
    if (button == Button::Back || (tapped && y >= 190)) {
        playerPanel = PlayerPanel::Closed;
        return;
    }
    if (button == Button::Up || button == Button::Down)
        playerRow = 1 - playerRow;
    if (tapped && x >= 24 && x < 296) {
        if (y >= 82 && y < 124)
            playerRow = 0;
        else if (y >= 134 && y < 176)
            playerRow = 1;
        else
            return;
        button = Button::Confirm;
    }
    if (button != Button::Confirm)
        return;
    if (playerRow == 0)
        chooseMii();
    else
        switchPlayer(Player{"", "Guest", true});
}

}
