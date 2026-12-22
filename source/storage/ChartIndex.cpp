#include "storage/ChartIndex.hpp"
#include "beatmap/Beatmap.hpp"

namespace practice {

ChartIndex::ChartIndex(const std::vector<Beatmap>& songs, const std::string& directory)
{
    const auto prefix = directory + "/";
    for (const auto& song : songs) {
        const auto slash = song.path.rfind('/');
        if (slash == song.path.npos || slash < prefix.size() || song.path.compare(0, prefix.size(), prefix))
            continue;
        const auto file = song.path.substr(slash + 1);
        StorageChart chart{file, song.version.empty() ? file : song.version};
        chart.title = song.title;
        chart.artist = song.artist;
        chart.audio = song.audio;
        chart.background = song.background;
        // The game doesn't keep file sizes. The first lookup fills this one in.
        folders[song.path.substr(prefix.size(), slash - prefix.size())][file] = {std::move(chart), false};
    }
}

const StorageChart* ChartIndex::find(const std::string& folder, const std::string& file, std::uint64_t bytes)
{
    const auto song = folders.find(folder);
    if (song == folders.end())
        return nullptr;
    const auto found = song->second.find(file);
    if (found == song->second.end())
        return nullptr;
    auto& entry = found->second;
    if (!entry.sized) {
        entry.chart.bytes = bytes;
        entry.sized = true;
    }
    return entry.chart.bytes == bytes ? &entry.chart : nullptr;
}

void ChartIndex::add(const std::string& folder, const StorageChart& chart)
{
    folders[folder][chart.file] = {chart, true};
}

void ChartIndex::forget(const std::string& folder)
{
    folders.erase(folder);
}

}
