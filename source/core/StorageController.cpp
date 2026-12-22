#include "core/StorageController.hpp"
#include <utility>

namespace practice {

void StorageController::open()
{
    view = {};
    message = nullptr;
    scanFailed = false;
    pending = Action::OpenStorage;
}

void StorageController::request(Action action)
{
    message = nullptr;
    pending = action;
}

void StorageController::refresh(const StorageHost& host)
{
    usage = files.usage(host.playerDirectory());
    if (view.browsing()) {
        scanFailed = !files.scan();
        view.refresh(files);
    }
}

bool StorageController::refreshFolder(StorageHost& host, const std::string& name)
{
    const auto size = [&] {
        const auto* folder = files.find(name);
        return folder ? folder->bytes : 0;
    };
    const auto before = size();
    if (scanFailed || !usage.songsKnown || usage.songs < before || !files.rescan(name))
        return false;
    usage.songs = usage.songs - before + size();
    host.refreshSong(name);
    view.refresh(files);
    return true;
}

void StorageController::remove(StorageHost& host, bool wholeFolder)
{
    bool removed = false;
    const auto name = wholeFolder ? files.folders[view.focus].name : view.folder;
    if (wholeFolder)
        removed = files.removeFolder(name);
    else if (auto folder = files.find(name))
        removed = files.removeChart(name, folder->charts[view.focus].file);
    const bool updated = refreshFolder(host, name);
    if (!updated)
        host.refreshLibrary();
    const bool cacheOk = host.manageCache(false);
    if (updated)
        usage = files.usage(host.playerDirectory(), usage.songs);
    else
        refresh(host);
    message = !removed ? "Delete incomplete. Library refreshed." :
              !cacheOk ? "Deleted. Cache cleanup failed." : "Deleted. Records kept.";
}

void StorageController::run(StorageHost& host)
{
    const auto action = pending;
    pending = Action::None;
    switch (action) {
    case Action::OpenStorage:
        refresh(host);
        break;
    case Action::StartWireless:
        if (auto error = host.startWireless()) {
            view.closeWireless();
            message = error;
        }
        break;
    case Action::ManageBeatmaps:
        scanFailed = !files.scan();
        view.showFolders(files);
        break;
    case Action::ResetAppData:
        host.resetPlayers(files.resetAppData());
        break;
    case Action::StorageBudget:
    case Action::ResetSettings: {
        const bool reset = action == Action::ResetSettings;
        Controls next = reset ? Controls{} : host.controls();
        if (!reset)
            next.cacheMiB = stepCacheLimit(next.cacheMiB, view.direction);
        if (!host.saveSettings(next)) {
            message = "Settings could not be saved";
            break;
        }
        const bool ok = host.manageCache(false);
        usage = files.usage(host.playerDirectory());
        message = !ok ? "Settings saved. Cache cleanup failed." : reset ? "Settings reset" : "Cache limit saved";
        break;
    }
    case Action::CleanCache:
    case Action::ClearCache: {
        const bool clear = action == Action::ClearCache;
        const bool ok = host.manageCache(clear);
        usage = files.usage(host.playerDirectory());
        message = !ok ? "Cache cleanup failed" : clear ? "Artwork cache cleared" : "Unused artwork cleaned";
        break;
    }
    case Action::ResetScores: {
        const auto result = host.resetScores();
        usage = files.usage(host.playerDirectory());
        message = result == Profile::Reset::Complete ? "Scores reset" :
                  result == Profile::Reset::Saved ? "Scores reset. Backup update failed." : "Scores could not be reset";
        break;
    }
    case Action::DeleteChart:
    case Action::DeleteFolder:
        remove(host, action == Action::DeleteFolder);
        break;
    default:
        break;
    }
}

void StorageController::finishImport(StorageHost& host)
{
    host.refreshLibrary();
    if (!host.manageCache(false))
        message = "Library updated. Cache cleanup failed";
    refresh(host);
}

void StorageController::finishWireless(StorageHost& host, bool failed)
{
    view.closeWireless();
    files.folders.clear();
    host.refreshLibrary();
    const bool cacheOk = host.manageCache(false);
    refresh(host);
    if (std::exchange(wirelessInterrupted, false))
        message = cacheOk ? "Wireless stopped during suspend" : "Wireless stopped. Cache cleanup failed.";
    else if (failed)
        message = cacheOk ? "Wireless transfer ended early" : "Wireless error. Cache cleanup failed.";
    else
        message = cacheOk ? "Wireless transfer stopped" : "Wireless stopped. Cache cleanup failed.";
}

void StorageController::suspend(bool transferring)
{
    if (transferring)
        wirelessInterrupted = true;
    if (pending == Action::StartWireless) {
        pending = Action::None;
        view.closeWireless();
        message = "Wireless start canceled during suspend";
    }
    view.cancelTouch();
}

}
