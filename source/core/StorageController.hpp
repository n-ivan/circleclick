#pragma once

#include "core/StorageView.hpp"
#include "input/Controls.hpp"
#include "storage/Profile.hpp"

namespace practice {

// What storage management needs from the rest of the app. The console code implements it
// with the renderer, audio and workers. Tests use a stand-in.
class StorageHost {
public:
    virtual ~StorageHost() = default;
    virtual std::string playerDirectory() const = 0;
    virtual const Controls& controls() const = 0;
    virtual void refreshLibrary() = 0;
    virtual void refreshSong(const std::string& folder) = 0;
    // Applies the current cache limit, or removes all cached artwork when clear is set.
    virtual bool manageCache(bool clear) = 0;
    // Returns an error to show, or null once the transfer is running.
    virtual const char* startWireless() = 0;
    // Saves first and only applies settings that were written.
    virtual bool saveSettings(const Controls& next) = 0;
    virtual Profile::Reset resetScores() = 0;
    // Returns to player selection after a full reset.
    virtual void resetPlayers(bool complete) = 0;
};

// Runs the Storage screens: one requested action at a time, then the lists, sizes and
// message that describe the result.
class StorageController {
public:
    explicit StorageController(std::string root) : files(std::move(root)) {}

    Storage files;
    StorageView view;
    StorageUsage usage;
    const char* message = nullptr;

    void open();
    void close() { files.folders.clear(); }
    // Actions wait until music has stopped, so the caller runs them from the frame loop.
    void request(Action action);
    bool busy() const { return pending != Action::None; }
    Action working() const { return pending; }
    void run(StorageHost& host);
    bool incomplete() const { return scanFailed; }

    void finishImport(StorageHost& host);
    void finishWireless(StorageHost& host, bool failed);
    // Call when the console suspends. A transfer that has not started yet is cancelled.
    void suspend(bool transferring);

private:
    Action pending = Action::None;
    bool scanFailed = false;
    bool wirelessInterrupted = false;

    void refresh(const StorageHost& host);
    bool refreshFolder(StorageHost& host, const std::string& name);
    void remove(StorageHost& host, bool wholeFolder);
};

}
