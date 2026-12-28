#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace practice {

struct Controls;
class ChartIndex;

struct StorageChart {
    std::string file, name;
    std::uint64_t bytes = 0;
    enum class Issue { None, Invalid, MissingAudio } issue = Issue::None;
    std::string title{}, artist{}, audio{}, background{};
};

struct StorageFolder {
    std::string name;
    std::uint64_t bytes = 0;
    std::vector<StorageChart> charts;
    int broken = 0;
    // Audio and artwork at the top of the folder that aren't empty. Only filled by indexed scans.
    std::vector<std::string> media{};
};

struct StorageUsage {
    std::uint64_t scores = 0, settings = 0, archives = 0, skins = 0;
    bool scoresKnown = false, settingsKnown = false, archivesKnown = false, skinsKnown = false;
    std::uint64_t songs = 0, cache = 0, free = 0;
    bool songsKnown = false, cacheKnown = false, freeKnown = false;
};

class Storage {
public:
    explicit Storage(std::string root) : root(std::move(root)) {}
    // Pass songBytes when the size of Songs is already known, to avoid walking every song.
    StorageUsage usage(const std::string& playerRoot = {}, std::optional<std::uint64_t> songBytes = {}) const;
    // An index supplies charts it already knows and collects the rest. It also fills in media.
    bool scan(ChartIndex* index = nullptr);
    // Updates one folder after a change. The result matches a full scan.
    bool rescan(const std::string& name);
    bool resetAppData();
    const StorageFolder* find(const std::string& name) const;
    bool removeChart(const std::string& folder, const std::string& file) const;
    bool removeFolder(const std::string& folder) const;
    bool removeSkin(const std::string& name) const;
    // Call only while no import or wireless transfer can be running.
    bool removeInterruptedImports() const;

    std::vector<StorageFolder> folders;
    // Everything in Songs as of the last scan, including files that belong to no listed folder.
    std::uint64_t songBytes = 0;

private:
    std::string root;
};

bool loadSettings(Controls& controls, const std::string& path);
bool saveSettings(const Controls& controls, const std::string& path);
int stepCacheLimit(int limit, int direction);

}
