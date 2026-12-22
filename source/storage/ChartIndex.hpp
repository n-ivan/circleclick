#pragma once

#include "storage/Storage.hpp"
#include <map>
#include <string>
#include <vector>

namespace practice {

struct Beatmap;

// Remembers what each chart contains, so listing the library doesn't read them all again.
class ChartIndex {
public:
    ChartIndex() = default;
    // Starts with charts the game has already loaded from the songs directory.
    ChartIndex(const std::vector<Beatmap>& songs, const std::string& directory);

    // Finds a chart unless its size has changed since it was read.
    const StorageChart* find(const std::string& folder, const std::string& file, std::uint64_t bytes);
    void add(const std::string& folder, const StorageChart& chart);
    // Call before deleting from a song folder, in case another version is installed later.
    void forget(const std::string& folder);

private:
    struct Entry {
        StorageChart chart;
        bool sized = true;
    };
    std::map<std::string, std::map<std::string, Entry>> folders;
};

}
