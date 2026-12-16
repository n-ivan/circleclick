#include "graphics/ArtworkCache.hpp"
#include "graphics/CacheBudget.hpp"
#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <sys/stat.h>
#include <tuple>
#include <unordered_map>
#include <unistd.h>
#ifdef __3DS__
#include <3ds.h>
#else
#include <sys/statvfs.h>
#endif

namespace practice {
namespace {

std::uint64_t allocated(std::uint64_t bytes, std::uint64_t unit)
{
    return unit ? ((bytes + unit - 1) / unit) * unit : bytes;
}

bool textureName(std::string_view name)
{
    return name.size() == 12 && name.substr(8) == ".bin" &&
           name.substr(0, 8).find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

int cacheStat(const std::string& path, struct stat& info)
{
#ifdef __3DS__
    // The SD device uses FAT and only implements stat.
    return stat(path.c_str(), &info);
#else
    return lstat(path.c_str(), &info);
#endif
}

bool ensureDirectory(const std::string& path)
{
    if (mkdir(path.c_str(), 0777) == 0)
        return true;
    struct stat info{};
    return cacheStat(path, info) == 0 && S_ISDIR(info.st_mode);
}

bool removeFile(const std::string& path)
{
    return unlink(path.c_str()) == 0 || errno == ENOENT;
}

}

ArtworkCache::ArtworkCache(std::string root, SpaceQuery query)
    : root(std::move(root)), directory(this->root + "/cache/backgrounds"), query(query)
{
}

ArtworkCache::Space ArtworkCache::diskSpace([[maybe_unused]] const std::string& root)
{
#ifdef __3DS__
    FS_ArchiveResource sd{};
    if (R_SUCCEEDED(FSUSER_GetSdmcArchiveResource(&sd)))
        return {std::uint64_t(sd.freeClusters) * sd.clusterSize, sd.clusterSize};
#else
    struct statvfs fs{};
    if (statvfs(root.c_str(), &fs) == 0)
        return {std::uint64_t(fs.f_bavail) * fs.f_frsize, fs.f_frsize};
#endif
    return {};
}

bool ArtworkCache::manage(int limitMiB, bool clear, const std::vector<std::string_view>& sources)
{
    if (!validCacheMiB(limitMiB))
        return false;
    indexed = false;
    entries.clear();
    clock = 0;
    capacity = std::uint64_t(limitMiB) * 1024 * 1024 /
               allocated(TextureStore::entryBytes, query(root).allocationUnit);

    struct stat info{};
    if (cacheStat(directory, info)) {
        indexed = errno == ENOENT;
        return indexed;
    }
    if (!S_ISDIR(info.st_mode))
        return false;
    auto dir = opendir(directory.c_str());
    if (!dir)
        return false;
    bool success = true;
    std::vector<std::string> files;
    for (;;) {
        errno = 0;
        auto item = readdir(dir);
        if (!item) {
            success = errno == 0;
            break;
        }
        std::string name = item->d_name;
#ifdef __3DS__
        // FAT can return short names in uppercase.
        for (auto& ch : name)
            if (ch >= 'A' && ch <= 'Z')
                ch += 'a' - 'A';
#endif
        if (textureName(name) || (name.size() == 16 && name.substr(12) == ".tmp" &&
                                  textureName(std::string_view(name).substr(0, 12))))
            files.push_back(std::move(name));
    }
    if (closedir(dir))
        success = false;

    std::unordered_multimap<std::string, std::string_view> live;
    if (!clear && capacity && !files.empty())
        for (auto source : sources)
            if (!source.empty())
                live.emplace(TextureStore::name(source), source);

    for (const auto& name : files) {
        auto path = directory + "/" + name;
        if (cacheStat(path, info)) {
            success &= errno == ENOENT;
            continue;
        }
        if (!S_ISREG(info.st_mode))
            continue;
        auto range = live.equal_range(name);
        std::uint64_t used = 0;
        auto valid = std::any_of(range.first, range.second, [&](const auto& candidate) {
            return TextureStore(directory, std::string(candidate.second)).cached(used);
        });
        if (valid) {
            // A damaged recency value must leave room for the counter to advance.
            if (used >= (std::uint64_t{1} << 63))
                used = 0;
            entries.emplace(name, Entry{used, info.st_mtime, info.st_size == TextureStore::entryBytes});
            clock = std::max(clock, used);
        } else {
            success &= removeFile(path);
        }
    }

    const std::atomic<bool> cancel{false};
    success &= trim(capacity, cancel);
    indexed = success;
    return success;
}

bool ArtworkCache::roomForEntry() const
{
    auto space = query(root);
    return space.allocationUnit && space.freeBytes >=
           reserveBytes + allocated(TextureStore::entryBytes, space.allocationUnit) + space.allocationUnit;
}

bool ArtworkCache::canWarm(const std::string& source) const
{
    return hasWarmSpace() && entries.count(TextureStore::name(source)) == 0 && roomForEntry();
}

bool ArtworkCache::read(const std::string& source, std::uint16_t* pixels, const std::atomic<bool>& cancel)
{
    if (!indexed || !capacity || cancel)
        return false;
    auto entry = entries.find(TextureStore::name(source));
    if (entry == entries.end())
        return false;
    TextureStore store(directory, source);
    if (!store.read(pixels, cancel))
        return false;
    bool canTouch = entry->second.hasRecency;
    if (!canTouch && !cancel) {
        auto space = query(root);
        auto extra = allocated(TextureStore::entryBytes, space.allocationUnit) -
                     allocated(TextureStore::legacyBytes, space.allocationUnit);
        canTouch = space.allocationUnit && (!extra || space.freeBytes >= reserveBytes + extra);
    }
    auto used = ++clock;
    if (canTouch && !cancel && store.touch(used))
        entry->second.hasRecency = true;
    entry->second.used = used;
    return true;
}

bool ArtworkCache::erase(Entries::iterator entry)
{
    if (!removeFile(directory + "/" + entry->first))
        return false;
    entries.erase(entry);
    return true;
}

bool ArtworkCache::trim(std::size_t count, const std::atomic<bool>& cancel)
{
    if (entries.size() <= count)
        return true;
    std::vector<Entries::iterator> order;
    order.reserve(entries.size());
    for (auto entry = entries.begin(); entry != entries.end(); ++entry)
        order.push_back(entry);
    auto end = order.begin() + (entries.size() - count);
    std::partial_sort(order.begin(), end, order.end(), [](auto a, auto b) {
        return std::tie(a->second.used, a->second.modified, a->first) <
               std::tie(b->second.used, b->second.modified, b->first);
    });
    for (auto entry = order.begin(); entry != end; ++entry)
        if (cancel || !erase(*entry))
            return false;
    return true;
}

bool ArtworkCache::write(const std::string& source, const std::uint16_t* pixels,
                         const std::atomic<bool>& cancel, bool idle)
{
    if (!indexed || !capacity || cancel || !roomForEntry())
        return false;
    auto name = TextureStore::name(source);
    auto existing = entries.find(name);
    if (idle && (existing != entries.end() || entries.size() >= capacity))
        return false;
    TextureStore store(directory, source);
    if (store.path().empty() || !ensureDirectory(root) || !ensureDirectory(root + "/cache") ||
        !ensureDirectory(directory) || !roomForEntry() || cancel)
        return false;

    if (entries.size() >= capacity) {
        // A replacement at capacity can reuse its own space for staging.
        if (existing != entries.end() ? !erase(existing) : !trim(capacity - 1, cancel))
            return false;
    }
    auto used = ++clock;
    if (!store.write(pixels, cancel, used)) {
        if (!removeFile(store.path() + ".tmp"))
            indexed = false;
        return false;
    }
    entries.insert_or_assign(name, Entry{used, 0, true});
    return true;
}

}
