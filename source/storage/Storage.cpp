#include "storage/Storage.hpp"
#include "storage/ChartIndex.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "input/Controls.hpp"
#include "storage/Files.hpp"
#include "storage/Import.hpp"
#include <algorithm>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __3DS__
#include <3ds.h>
#else
#include <sys/statvfs.h>
#endif

namespace practice {
namespace {

bool directory(const std::string& path)
{
    return files::kind(path) == files::Kind::Directory;
}

bool component(const std::string& name)
{
    return !name.empty() && name.front() != '.' && name.find_first_of("/\\:") == std::string::npos &&
           name.find('\0') == std::string::npos;
}

// Keeps going after a failed visit so one unreadable item cannot hide the rest.
template<class Visit>
bool visitAll(const std::string& path, Visit visit)
{
    bool ok = true;
    const bool read = files::list(path, [&](const files::Entry& entry) {
        ok = visit(std::string(entry.name), entry) && ok;
        return true;
    });
    return read && ok;
}

bool bytesUsed(const std::string& path, std::uint64_t& bytes)
{
    return visitAll(path, [&](const std::string& name, const files::Entry& entry) {
        bytes += entry.bytes;
        return entry.kind != files::Kind::Directory || bytesUsed(path + "/" + name, bytes);
    });
}

bool bytesUsedIfPresent(const std::string& path, std::uint64_t& bytes)
{
    const auto kind = files::kind(path);
    return kind == files::Kind::Missing || (kind == files::Kind::Directory && bytesUsed(path, bytes));
}

bool removeTree(const std::string& path)
{
    struct stat info{};
    if (files::status(path, info))
        return false;
    if (!S_ISDIR(info.st_mode))
        return !unlink(path.c_str());
    // Collect the names before removing entries so FAT directory iteration cannot skip any.
    std::vector<std::string> names;
    if (!visitAll(path, [&](const std::string& name, const files::Entry&) {
        names.push_back(name);
        return true;
    }))
        return false;
    for (const auto& name : names)
        if (!removeTree(path + "/" + name))
            return false;
    return !rmdir(path.c_str());
}

StorageChart describeChart(const std::string& folder, const std::string& name, std::uint64_t bytes)
{
    Beatmap map;
    StorageChart chart{name, name, bytes};
    if (!map.load(folder + "/" + name, true)) {
        chart.issue = StorageChart::Issue::Invalid;
    } else {
        struct stat info{};
        if (stat(map.audio.c_str(), &info) || !S_ISREG(info.st_mode) || info.st_size <= 0)
            chart.issue = StorageChart::Issue::MissingAudio;
    }
    if (!map.version.empty())
        chart.name = map.version;
    chart.title = std::move(map.title);
    chart.artist = std::move(map.artist);
    chart.audio = std::move(map.audio);
    chart.background = std::move(map.background);
    return chart;
}

bool scanFolder(const std::string& songs, const std::string& name, StorageFolder& folder, ChartIndex* index = nullptr)
{
    const auto path = songs + "/" + name;
    folder.name = name;
    const bool complete = visitAll(path, [&](const std::string& file, const files::Entry& entry) {
        if (entry.kind == files::Kind::Directory)
            return bytesUsed(path + "/" + file, folder.bytes);
        if (entry.kind != files::Kind::File)
            return true;
        folder.bytes += entry.bytes;
        if (index && entry.bytes && (extension(file, ".mp3") || extension(file, ".ogg") || extension(file, ".jpg") ||
                                     extension(file, ".jpeg") || extension(file, ".png")))
            folder.media.push_back(file);
        if (component(file) && extension(file, ".osu")) {
            const auto* known = index ? index->find(name, file, entry.bytes) : nullptr;
            auto chart = known ? *known : describeChart(path, file, entry.bytes);
            if (index && !known)
                index->add(name, chart);
            folder.broken += chart.issue != StorageChart::Issue::None;
            folder.charts.push_back(std::move(chart));
        }
        return true;
    });
    std::sort(folder.charts.begin(), folder.charts.end(), [](const auto& left, const auto& right) {
        return left.bytes != right.bytes ? left.bytes > right.bytes : left.file < right.file;
    });
    return complete;
}

void sortFolders(std::vector<StorageFolder>& folders)
{
    std::sort(folders.begin(), folders.end(), [](const auto& left, const auto& right) {
        return left.bytes != right.bytes ? left.bytes > right.bytes : left.name < right.name;
    });
}

}

StorageUsage Storage::usage(const std::string& playerRoot, std::optional<std::uint64_t> songBytes) const
{
    StorageUsage result;
    auto countFile = [&](const char* name, std::uint64_t& bytes) {
        struct stat info{};
        if (files::status((playerRoot.empty() ? root : playerRoot) + "/" + name, info))
            return errno == ENOENT;
        if (!S_ISREG(info.st_mode))
            return false;
        bytes += info.st_size;
        return true;
    };
    result.scoresKnown = countFile("profile.a", result.scores) && countFile("profile.b", result.scores);
    result.settingsKnown = countFile("controls.cfg", result.settings) &&
                           countFile("controls.cfg.backup", result.settings) &&
                           countFile("controls.cfg.new", result.settings);
    result.archivesKnown = bytesUsedIfPresent(root + "/Import", result.archives);
    result.skinsKnown = bytesUsedIfPresent(root + "/Skins", result.skins);
    result.songsKnown = songBytes || bytesUsedIfPresent(root + "/Songs", result.songs);
    if (songBytes)
        result.songs = *songBytes;
    result.cacheKnown = bytesUsedIfPresent(root + "/cache", result.cache);
#ifdef __3DS__
    FS_ArchiveResource sd{};
    result.freeKnown = R_SUCCEEDED(FSUSER_GetSdmcArchiveResource(&sd));
    if (result.freeKnown)
        result.free = std::uint64_t(sd.freeClusters) * sd.clusterSize;
#else
    struct statvfs info{};
    result.freeKnown = !statvfs(root.c_str(), &info);
    if (result.freeKnown)
        result.free = std::uint64_t(info.f_bavail) * info.f_frsize;
#endif
    return result;
}

bool Storage::resetAppData()
{
    if (root.empty() || !directory(root))
        return false;
    folders.clear();
    for (const auto* name : {"Songs", "Skins", "cache", "players"}) {
        const auto path = root + "/" + name;
        struct stat info{};
        if (files::status(path, info)) {
            if (errno != ENOENT)
                return false;
        } else if (!S_ISDIR(info.st_mode) || !removeTree(path)) {
            return false;
        }
    }
    return files::discard(root + "/last-player") && files::discard(root + "/last-player.new") &&
           files::discard(root + "/last-player.backup");
}

bool Storage::scan(ChartIndex* index)
{
    folders.clear();
    songBytes = 0;
    const auto songs = root + "/Songs";
    struct stat info{};
    if (files::status(songs, info))
        return errno == ENOENT;
    if (!S_ISDIR(info.st_mode))
        return false;
    bool ok = visitAll(songs, [&](const std::string& name, const files::Entry& entry) {
        songBytes += entry.bytes;
        if (entry.kind != files::Kind::Directory)
            return true;
        if (!component(name))
            return bytesUsed(songs + "/" + name, songBytes);
        folders.emplace_back();
        const bool complete = scanFolder(songs, name, folders.back(), index);
        songBytes += folders.back().bytes;
        return complete;
    });
    sortFolders(folders);
    return ok;
}

bool Storage::rescan(const std::string& name)
{
    const auto songs = root + "/Songs";
    if (!component(name) || !directory(songs))
        return false;
    folders.erase(std::remove_if(folders.begin(), folders.end(), [&](const auto& folder) { return folder.name == name; }),
                  folders.end());
    struct stat info{};
    if (files::status(songs + "/" + name, info))
        return errno == ENOENT;
    if (!S_ISDIR(info.st_mode))
        return true;
    folders.emplace_back();
    const bool ok = scanFolder(songs, name, folders.back());
    sortFolders(folders);
    return ok;
}

const StorageFolder* Storage::find(const std::string& name) const
{
    auto match = std::find_if(folders.begin(), folders.end(), [&](const auto& folder) { return folder.name == name; });
    return match == folders.end() ? nullptr : &*match;
}

bool Storage::removeChart(const std::string& folder, const std::string& file) const
{
    if (!component(folder) || !component(file) || !extension(file, ".osu"))
        return false;
    const auto songs = root + "/Songs";
    const auto path = songs + "/" + folder;
    const auto chart = path + "/" + file;
    return directory(root) && directory(songs) && directory(path) &&
           files::kind(chart) == files::Kind::File && !unlink(chart.c_str());
}

bool Storage::removeFolder(const std::string& folder) const
{
    if (!component(folder))
        return false;
    const auto songs = root + "/Songs";
    const auto path = songs + "/" + folder;
    return directory(root) && directory(songs) && directory(path) && removeTree(path);
}

bool Storage::removeSkin(const std::string& name) const
{
    const auto skins = root + "/Skins";
    const auto path = skins + "/" + name;
    return component(name) && directory(root) && directory(skins) && directory(path) && removeTree(path);
}

bool Storage::removeInterruptedImports() const
{
    if (!directory(root))
        return false;
    const auto clean = [](const std::string& parent) {
        if (!directory(parent))
            return false;
        // Collect the names before removing entries so FAT directory iteration cannot skip any.
        std::vector<std::string> leftovers;
        bool ok = visitAll(parent, [&](const std::string& name, const files::Entry& entry) {
            if (Import::isStagingFolder(name) && entry.kind == files::Kind::Directory)
                leftovers.push_back(name);
            return true;
        });
        for (const auto& name : leftovers)
            ok = removeTree(parent + "/" + name) && ok;
        return ok;
    };
    const auto skins = root + "/Skins";
    const bool skinsClean = files::kind(skins) == files::Kind::Missing || clean(skins);
    return clean(root + "/Songs") && skinsClean;
}

bool loadSettings(Controls& controls, const std::string& path)
{
    auto load = [&](const std::string& from) {
        return files::kind(from) == files::Kind::File && controls.load(from.c_str());
    };
    return load(path) || load(files::backupPath(path));
}

bool saveSettings(const Controls& controls, const std::string& path)
{
    const auto pending = files::pendingPath(path);
    const auto backup = files::backupPath(path);
    const auto current = files::kind(path);
    const bool usable = current == files::Kind::File || current == files::Kind::Missing;
    const auto previous = files::kind(backup);
    if (!usable || (previous != files::Kind::File && previous != files::Kind::Missing) || !files::discard(pending))
        return false;
    // A damaged file must not take the place of a readable backup.
    if (!controls.save(pending.c_str()) || !files::replace(path, Controls{}.load(path.c_str()))) {
        files::discard(pending);
        return false;
    }
    files::discard(backup);
    return true;
}

int stepCacheLimit(int limit, int direction)
{
    constexpr int limits[] = {0, 16, 32, 64, 128, 256};
    auto current = std::find(std::begin(limits), std::end(limits), limit);
    int index = current == std::end(limits) ? 3 : int(current - std::begin(limits));
    return limits[(index + (direction < 0 ? 5 : 1)) % 6];
}

}
