#include "core/Application.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "graphics/Renderer.hpp"
#include <sys/stat.h>

namespace practice {

void createAppDirectory()
{
    mkdir(paths::root, 0777);
}

class Application::StorageAccess final : public StorageHost {
public:
    StorageAccess(Application& app, Renderer& renderer) : app(app), renderer(renderer) {}

    std::string playerDirectory() const override { return app.players.directory(app.player); }
    const Controls& controls() const override { return app.controls; }
    void refreshLibrary() override { app.refreshLibrary(); }
    bool manageCache(bool clear) override { return renderer.manageCache(app.controls.cacheMiB, clear); }

    void refreshSong(const std::string& folder) override
    {
        app.menuMusic.stop(app.music);
        rescanSong(app.songs, paths::songs, folder);
        app.showLibrary();
    }

    const char* startWireless() override
    {
        createAppDirectory();
        return app.wireless.start(app.songs);
    }

    bool saveSettings(const Controls& next) override
    {
        createAppDirectory();
        app.saveFailed = !practice::saveSettings(next, app.configPath);
        if (app.saveFailed)
            return false;
        app.controls = next;
        app.sliderDirty = false;
        app.audio.volume(next.hitVolume);
        app.audio.uiVolume(next.uiVolume);
        app.music.volume(next.musicVolume);
        return true;
    }

    Profile::Reset resetScores() override
    {
        createAppDirectory();
        const auto result = app.profile.resetScores(app.profilePath);
        app.profileSaveFailed = result == Profile::Reset::Failed;
        if (!app.profileSaveFailed) {
            app.profileInvalid = false;
            app.comparison = {};
            app.menu.refresh(app.songs, app.profile);
        }
        return result;
    }

    void resetPlayers(bool complete) override
    {
        app.sliderDirty = false;
        app.leaderboard.clear();
        app.selected = {};
        app.progressionMessage = nullptr;
        app.songs.clear();
        app.switchPlayer(Player{"", "Guest", true});
        app.refreshLibrary();
        manageCache(false);
        app.playerRow = 0;
        app.playerPanel = complete ? PlayerPanel::Choose : PlayerPanel::Error;
        app.playerError = complete ? nullptr : "Reset incomplete. Check the SD card.";
    }

private:
    Application& app;
    Renderer& renderer;
};

void Application::openStorage(Renderer& renderer)
{
    menu.show(Page::Storage);
    music.pause(true);
    menuMusic.stop(music);
    audio.clear();
    renderer.suspendArtwork();
    storage.open();
}

void Application::finishImport(Renderer& renderer)
{
    StorageAccess host(*this, renderer);
    storage.finishImport(host);
    // Read the chosen skin again in case its files changed.
    renderer.reloadSkin();
}

void Application::serviceStorage(Renderer& renderer)
{
    StorageAccess host(*this, renderer);
    const auto transfer = wireless.poll();
    if (transfer != WirelessMode::Completion::Pending)
        storage.finishWireless(host, transfer == WirelessMode::Completion::Failed);
    storage.view.receiving = wireless.transfer().receiving && !wireless.stopping() && !wireless.finishing();
    if (storage.busy() && music.tryStop())
        storage.run(host);
}

}
