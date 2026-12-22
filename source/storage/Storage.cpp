#include "storage/Storage.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "input/Controls.hpp"
#include "storage/Import.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __3DS__
#include <3ds.h>
#else
#include <sys/statvfs.h>
#endif

namespace practice {
namespace {

int inspect(const std::string& path, struct stat& info)
{
#ifdef __3DS__
    return stat(path.c_str(), &info);
#else
    return lstat(path.c_str(), &info);
#endif
}

bool directory(const std::string& path)
{
    struct stat info{};
    return !inspect(path, info) && S_ISDIR(info.st_mode);
}

bool component(const std::string& name)
{
    return !name.empty() && name.front() != '.' && name.find_first_of("/\\:") == std::string::npos &&
           name.find('\0') == std::string::npos;
}

template<class Visit>
bool entries(const std::string& path, Visit visit)
{
    auto dir = opendir(path.c_str());
    if (!dir)
        return false;
    bool ok = true;
    while (true) {
        errno = 0;
        auto entry = readdir(dir);
        if (!entry) {
            ok = !errno && ok;
            break;
        }
        const std::string name = entry->d_name;
        if (name != "." && name != "..")
            ok = visit(name) && ok;
    }
    return !closedir(dir) && ok;
}

bool bytesUsed(const std::string& path, std::uint64_t& bytes, bool missingAllowed = false)
{
    struct stat info{};
    if (inspect(path, info))
        return missingAllowed && errno == ENOENT;
    if (S_ISREG(info.st_mode))
        bytes += info.st_size;
    if (!S_ISDIR(info.st_mode))
        return !missingAllowed;
    return entries(path, [&](const std::string& name) { return bytesUsed(path + "/" + name, bytes); });
}

bool removeTree(const std::string& path)
{
    struct stat info{};
    if (inspect(path, info))
        return false;
    if (!S_ISDIR(info.st_mode))
        return !unlink(path.c_str());
    // Collect the names before removing entries so FAT directory iteration cannot skip any.
    std::vector<std::string> names;
    if (!entries(path, [&](const std::string& name) {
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
    const bool complete = entries(path, [&](const std::string& file) {
        auto item = path + "/" + file;
        struct stat info{};
        if (inspect(item, info))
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

enum class File { Missing, Regular, Unusable };

File fileType(const std::string& path)
{
    struct stat info{};
    if (inspect(path, info))
        return errno == ENOENT ? File::Missing : File::Unusable;
    return S_ISREG(info.st_mode) ? File::Regular : File::Unusable;
}

bool discard(const std::string& path)
{
    auto type = fileType(path);
    return type == File::Missing || (type == File::Regular && !unlink(path.c_str()));
}

}

StorageUsage Storage::usage(const std::string& playerRoot, std::optional<std::uint64_t> songBytes) const
{
    StorageUsage result;
    auto countFile = [&](const char* name, std::uint64_t& bytes) {
        struct stat info{};
        if (inspect((playerRoot.empty() ? root : playerRoot) + "/" + name, info))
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
        if (inspect(path, info)) {
            if (errno != ENOENT)
                return false;
        } else if (!S_ISDIR(info.st_mode) || !removeTree(path)) {
            return false;
        }
    }
    return discard(root + "/last-player") && discard(root + "/last-player.new") &&
           discard(root + "/last-player.backup");
}

bool Storage::scan()
{
    folders.clear();
    const auto songs = root + "/Songs";
    struct stat info{};
    if (inspect(songs, info))
        return errno == ENOENT;
    if (!S_ISDIR(info.st_mode))
        return false;
    bool ok = entries(songs, [&](const std::string& name) {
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
    if (inspect(songs + "/" + name, info))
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
           fileType(chart) == File::Regular && !unlink(chart.c_str());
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
    bool ok = entries(songs, [&](const std::string& name) {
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
        return fileType(from) == File::Regular && controls.load(from.c_str());
    };
    return load(path) || load(path + ".backup");
}

bool saveSettings(const Controls& controls, const std::string& path)
{
    const auto pending = path + ".new";
    const auto backup = path + ".backup";
    const auto current = fileType(path);
    if (current == File::Unusable || fileType(backup) == File::Unusable || !discard(pending))
        return false;
    if (!controls.save(pending.c_str())) {
        discard(pending);
        return false;
    }
    // SD rename requires an unused destination. Keep a readable fallback until the new file is installed.
    Controls previous;
    if (current == File::Regular) {
        if (previous.load(path.c_str())) {
            if (!discard(backup) || std::rename(path.c_str(), backup.c_str())) {
                discard(pending);
                return false;
            }
        } else if (!discard(path)) {
            discard(pending);
            return false;
        }
    }
    if (std::rename(pending.c_str(), path.c_str())) {
        discard(pending);
        return false;
    }
    discard(backup);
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
