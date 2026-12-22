#include "storage/Storage.hpp"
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
    const bool read = files::entries(path, [&](std::string_view name) {
        ok = visit(std::string(name)) && ok;
        return true;
    });
    return read && ok;
}

bool bytesUsed(const std::string& path, std::uint64_t& bytes, bool missingAllowed = false)
{
    struct stat info{};
    if (files::status(path, info))
        return missingAllowed && errno == ENOENT;
    if (S_ISREG(info.st_mode))
        bytes += info.st_size;
    if (!S_ISDIR(info.st_mode))
        return !missingAllowed;
    return visitAll(path, [&](const std::string& name) { return bytesUsed(path + "/" + name, bytes); });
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
    if (!visitAll(path, [&](const std::string& name) {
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

bool scanFolder(const std::string& songs, const std::string& name, StorageFolder& folder)
{
    const auto path = songs + "/" + name;
    folder.name = name;
    const bool complete = visitAll(path, [&](const std::string& file) {
        auto item = path + "/" + file;
        struct stat info{};
        if (files::status(item, info))
            return false;
        if (S_ISDIR(info.st_mode))
            return bytesUsed(item, folder.bytes);
        if (!S_ISREG(info.st_mode))
            return true;
        folder.bytes += info.st_size;
        if (component(file) && extension(file, ".osu")) {
            auto chart = describeChart(path, file, info.st_size);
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
    result.archivesKnown = bytesUsed(root + "/Import", result.archives, true);
    result.songsKnown = songBytes || bytesUsed(root + "/Songs", result.songs, true);
    if (songBytes)
        result.songs = *songBytes;
    result.cacheKnown = bytesUsed(root + "/cache", result.cache, true);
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
    for (const auto* name : {"Songs", "cache", "players"}) {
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

bool Storage::scan()
{
    folders.clear();
    const auto songs = root + "/Songs";
    struct stat info{};
    if (files::status(songs, info))
        return errno == ENOENT;
    if (!S_ISDIR(info.st_mode))
        return false;
    bool ok = visitAll(songs, [&](const std::string& name) {
        if (!component(name) || !directory(songs + "/" + name))
            return true;
        folders.emplace_back();
        return scanFolder(songs, name, folders.back());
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

bool Storage::removeInterruptedImports() const
{
    const auto songs = root + "/Songs";
    if (!directory(root) || !directory(songs))
        return false;
    // Collect the names before removing entries so FAT directory iteration cannot skip any.
    std::vector<std::string> leftovers;
    bool ok = visitAll(songs, [&](const std::string& name) {
        if (Import::isStagingFolder(name) && directory(songs + "/" + name))
            leftovers.push_back(name);
        return true;
    });
    for (const auto& name : leftovers)
        ok = removeTree(songs + "/" + name) && ok;
    return ok;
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
