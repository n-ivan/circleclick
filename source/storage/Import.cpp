#include "storage/Import.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "storage/Files.hpp"
#include "storage/ImportText.hpp"
#include "storage/Skins.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <fcntl.h>
#include <map>
#include <memory>
#include <string_view>
#include <sys/stat.h>
#ifndef __EMSCRIPTEN__
#include <sys/statvfs.h>
#endif
#include <unistd.h>
#include <utility>
#include <zlib.h>
#if !defined(__3DS__) && !defined(__EMSCRIPTEN__)
#include <mutex>
#endif
#if defined(__3DS__)
#include <3ds.h>
#include <3ds/util/utf.h>
#elif defined(__linux__)
#include <linux/fs.h>
#include <sys/syscall.h>
#endif

namespace Import
{
namespace
{
constexpr std::uint32_t maxArchiveBytes = 1024 * 1024 * 1024;
constexpr std::uint32_t maxOutputBytes = 512 * 1024 * 1024;
constexpr std::size_t maxEntries = 4096;
constexpr unsigned maxStages = 4096;
constexpr std::string_view stagePrefix = ".cc-import-";
constexpr std::size_t maxPaths = 8192;
constexpr std::size_t maxName = 768;
constexpr std::size_t bufferSize = 128 * 1024; // Fewer, larger SD writes are faster.

using ReadExact = std::function<bool(void*, std::size_t)>;

std::string folded(std::string_view path)
{
    std::string result(path);
    for (char& ch : result) {
        if (ch >= 'A' && ch <= 'Z')
            ch += 'a' - 'A';
    }
    return result;
}

bool endsWith(std::string_view name, std::string_view suffix)
{
    return name.size() >= suffix.size() && name.substr(name.size() - suffix.size()) == suffix;
}

std::string child(const std::string& parent, const std::string& name)
{
    return parent.back() == '/' ? parent + name : parent + '/' + name;
}

bool safeComponent(std::string_view name)
{
    if (name.empty() || name.size() > 255 || name.back() == '.' || name.back() == ' ')
        return false;
#ifdef __EMSCRIPTEN__
    // MEMFS uses JavaScript object keys for directory entries.
    if (name == "__proto__" || !detail::validUtf8(name))
        return false;
#endif
    for (unsigned char ch : name) {
        if (ch < 32 || ch == 127 || std::string_view("<>:\"/\\|?*").find(ch) != std::string_view::npos)
            return false;
    }
    const auto base = folded(name.substr(0, name.find('.')));
    return base != "con" && base != "prn" && base != "aux" && base != "nul" &&
        !(base.size() == 4 && (base.compare(0, 3, "com") == 0 || base.compare(0, 3, "lpt") == 0) &&
          base.back() >= '1' && base.back() <= '9');
}

std::uint16_t word(const unsigned char* bytes)
{
    return bytes[0] | (std::uint16_t(bytes[1]) << 8);
}

std::uint32_t dword(const unsigned char* bytes)
{
    return word(bytes) | (std::uint32_t(word(bytes + 2)) << 16);
}

bool readAt(FILE* file, std::uint32_t offset, void* bytes, std::size_t size)
{
    return std::fseek(file, offset, SEEK_SET) == 0 && std::fread(bytes, 1, size, file) == size;
}

struct Entry
{
    std::string name;
    std::uint32_t offset;
    std::uint32_t compressed;
    std::uint32_t size;
    std::uint32_t crc;
    std::uint16_t flags;
    std::uint16_t method;
    std::uint32_t data = 0;
};

bool localEntry(FILE* file, Entry& entry, const std::string& originalName,
                std::uint32_t centralStart, std::uint32_t& end)
{
    std::array<unsigned char, 30> local{};
    if (entry.offset > centralStart || centralStart - entry.offset < local.size() ||
        !readAt(file, entry.offset, local.data(), local.size()) || dword(local.data()) != 0x04034b50 ||
        word(local.data() + 6) != entry.flags || word(local.data() + 8) != entry.method ||
        word(local.data() + 26) != originalName.size())
        return false;

    const bool descriptor = (entry.flags & 8) != 0;
    const auto matches = [descriptor](std::uint32_t localValue, std::uint32_t centralValue) {
        return localValue == centralValue || (descriptor && localValue == 0);
    };
    if (!matches(dword(local.data() + 14), entry.crc) ||
        !matches(dword(local.data() + 18), entry.compressed) ||
        !matches(dword(local.data() + 22), entry.size))
        return false;

    entry.data = entry.offset + local.size() + originalName.size() + word(local.data() + 28);
    if (entry.data > centralStart || entry.compressed > centralStart - entry.data)
        return false;
    std::string localName(originalName.size(), '\0');
    if (std::fread(localName.data(), 1, localName.size(), file) != localName.size() || localName != originalName)
        return false;
    end = entry.data + entry.compressed;
    if (!descriptor)
        return true;

    std::array<unsigned char, 16> trailer{};
    const auto remaining = std::min<std::size_t>(centralStart - end, trailer.size());
    if (remaining < 12 || !readAt(file, end, trailer.data(), remaining))
        return false;
    const auto matchesDescriptor = [&](const unsigned char* fields) {
        return dword(fields) == entry.crc && dword(fields + 4) == entry.compressed &&
            dword(fields + 8) == entry.size;
    };
    if (remaining == 16 && dword(trailer.data()) == 0x08074b50 && matchesDescriptor(trailer.data() + 4))
        end += 16;
    else if (matchesDescriptor(trailer.data()))
        end += 12;
    else
        return false;
    return true;
}

struct Path
{
    std::string name;
    bool directory;
    bool explicitEntry;
};

struct Plan
{
    std::vector<std::string> directories;
    std::vector<Entry> files;
    std::uint64_t bytes = 0;
    bool hasChart = false;
    bool skin = false;
};

bool addPath(std::map<std::string, Path>& paths, Plan& plan, const std::string& name, bool directory)
{
    std::size_t start = 0;
    for (int depth = 0; depth < 16; ++depth) {
        const auto slash = name.find('/', start);
        const bool last = slash == std::string::npos;
        if (!safeComponent(std::string_view(name).substr(start, last ? slash : slash - start)))
            return false;
        const auto path = name.substr(0, slash);
        const bool isDirectory = !last || directory;
        const auto result = paths.try_emplace(folded(path), Path{path, isDirectory, last});
        auto& existing = result.first->second;
        if (result.second) {
            if (paths.size() > maxPaths)
                return false;
            if (isDirectory)
                plan.directories.push_back(path);
        } else {
            if (existing.name != path || existing.directory != isDirectory || (last && existing.explicitEntry))
                return false;
            existing.explicitEntry |= last;
        }
        if (last)
            return true;
        start = slash + 1;
    }
    return false;
}

bool skipFile(const std::string& name, const Options& options)
{
    const auto dot = name.rfind('.');
    if (dot == std::string::npos)
        return false;
    const auto extension = std::string_view(name).substr(dot);
    constexpr std::string_view video[] = {
        ".3gp", ".asf", ".avi", ".ccv", ".flv", ".m2ts", ".m4v", ".mkv", ".mov", ".mp4",
        ".mpeg", ".mpg", ".mts", ".ogv", ".webm", ".wmv"
    };
    return (options.skipStoryboard && extension == ".osb") ||
        (options.skipVideo && std::find(std::begin(video), std::end(video), extension) != std::end(video));
}

// A skin keeps a few of its many files, so leave out the folders that would end up empty.
void dropEmptyDirectories(Plan& plan)
{
    auto unused = std::remove_if(plan.directories.begin(), plan.directories.end(), [&](const std::string& directory) {
        const auto prefix = directory + '/';
        return std::none_of(plan.files.begin(), plan.files.end(), [&](const Entry& entry) {
            return entry.name.compare(0, prefix.size(), prefix) == 0;
        });
    });
    plan.directories.erase(unused, plan.directories.end());
}

std::string inspect(FILE* file, const Options& options, const Progress& progress, Plan& plan)
{
    if (std::fseek(file, 0, SEEK_END) != 0)
        return "Cannot seek to the end of the archive.";
    const long length = std::ftell(file);
    if (length < 22 || static_cast<unsigned long>(length) > maxArchiveBytes)
        return "The archive is truncated or exceeds 1 GiB.";

    const auto tailStart = std::max(0L, length - 22 - 65535);
    std::vector<unsigned char> tail(length - tailStart);
    if (!readAt(file, tailStart, tail.data(), tail.size()))
        return "Cannot read the ZIP directory.";
    std::size_t marker = tail.size() - 22;
    while (dword(tail.data() + marker) != 0x06054b50 ||
           word(tail.data() + marker + 20) != tail.size() - marker - 22) {
        if (marker == 0)
            return "Cannot find the ZIP directory.";
        --marker;
    }
    const auto* footer = tail.data() + marker;
    const auto count = word(footer + 10);
    const auto centralStart = dword(footer + 16);
    const auto centralEnd = static_cast<std::uint32_t>(tailStart + marker);
    if (word(footer + 4) || word(footer + 6) || word(footer + 8) != count || count > maxEntries ||
        centralStart > centralEnd || dword(footer + 12) != centralEnd - centralStart)
        return "Unsupported or invalid ZIP directory.";

    std::uint32_t cursor = centralStart;
    std::map<std::string, Path> paths;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges;
    for (unsigned i = 0; i < count; ++i) {
        if (progress.cancelled())
            return {};
        std::array<unsigned char, 46> header{};
        if (centralEnd - cursor < header.size() || !readAt(file, cursor, header.data(), header.size()) ||
            dword(header.data()) != 0x02014b50)
            return "Invalid ZIP directory entry.";
        const auto nameSize = word(header.data() + 28);
        const auto recordSize = header.size() + nameSize + word(header.data() + 30) + word(header.data() + 32);
        if (nameSize == 0 || nameSize > maxName || recordSize > centralEnd - cursor)
            return "Invalid ZIP entry name or size.";
        std::string originalName(nameSize, '\0');
        if (std::fread(originalName.data(), 1, nameSize, file) != nameSize)
            return "Cannot read a ZIP entry name.";
        cursor += recordSize;

        Entry entry{originalName, dword(header.data() + 42), dword(header.data() + 20),
                    dword(header.data() + 24), dword(header.data() + 16),
                    word(header.data() + 8), word(header.data() + 10)};
        std::replace(entry.name.begin(), entry.name.end(), '\\', '/');
        const auto attributes = dword(header.data() + 38);
        const auto type = (attributes >> 16) & S_IFMT;
        const bool trailingSlash = entry.name.back() == '/';
        const bool directory = trailingSlash || type == S_IFDIR || (attributes & 0x10);
        if (trailingSlash)
            entry.name.pop_back();
        if ((type && type != S_IFREG && type != S_IFDIR) || (directory && (type == S_IFREG || entry.size)) ||
            word(header.data() + 34) || (entry.flags & ~0x080e) ||
            (entry.method != 0 && entry.method != 8) ||
            (entry.method == 0 && entry.compressed != entry.size))
            return "Unsupported ZIP entry type, compression or flags.";
        if (!addPath(paths, plan, entry.name, directory))
            return "Unsafe or conflicting ZIP entry path.";
        std::uint32_t end;
        if (!localEntry(file, entry, originalName, centralStart, end))
            return "Invalid ZIP entry header or data bounds.";
        ranges.emplace_back(entry.offset, end);
        const auto name = folded(entry.name);
        if (directory || (plan.skin ? !practice::usedBySkin(name) : skipFile(name, options)))
            continue;
        if (entry.size > maxOutputBytes - plan.bytes)
            return plan.skin ? "The extracted skin exceeds 512 MB." : "The extracted song exceeds 512 MB.";
        plan.bytes += entry.size;
        plan.hasChart |= name.find('/') == std::string::npos && endsWith(name, ".osu");
        plan.files.push_back(std::move(entry));
    }

    std::sort(ranges.begin(), ranges.end());
    for (std::size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].first < ranges[i - 1].second)
            return "ZIP entries overlap.";
    }
    if (cursor != centralEnd)
        return "Unexpected data in the ZIP directory.";
    if (plan.skin) {
        dropEmptyDirectories(plan);
        return plan.files.empty() ? "The skin has no images CircleClick can use." : std::string{};
    }
    if (!plan.hasChart)
        return "The archive has no .osu chart at its root.";
    return {};
}

std::string inspectStream(std::uint64_t length, const ReadExact& readExact,
                          const Progress& progress, Plan& plan)
{
    constexpr std::size_t recordSize = 10;
    constexpr std::size_t checksumSize = 4;
    std::array<unsigned char, 8> header{};
    if (length < header.size() + checksumSize ||
        length > header.size() + maxEntries * (recordSize + maxName) + checksumSize + maxOutputBytes)
        return "Invalid stream length.";

    auto remaining = length;
    uLong crc = crc32(0, Z_NULL, 0);
    const auto readManifest = [&](void* bytes, std::size_t size) {
        if (progress.cancelled() || size > remaining - checksumSize || !readExact(bytes, size))
            return false;
        remaining -= size;
        crc = crc32(crc, static_cast<const unsigned char*>(bytes), size);
        return true;
    };
    if (!readManifest(header.data(), header.size()) ||
        std::string_view(reinterpret_cast<const char*>(header.data()), 4) != "CCS1")
        return "Invalid stream header.";
    const auto count = dword(header.data() + 4);
    if (count == 0 || count > maxEntries)
        return "Invalid stream file count.";

    std::map<std::string, Path> paths;
    plan.files.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        std::array<unsigned char, recordSize> record{};
        if (!readManifest(record.data(), record.size()))
            return "Cannot read a stream manifest record.";
        const auto nameSize = word(record.data());
        const auto size = dword(record.data() + 2);
        if (nameSize == 0 || nameSize > maxName)
            return "Invalid stream file name length.";
        if (size > maxOutputBytes - plan.bytes)
            return plan.skin ? "The extracted skin exceeds 512 MB." : "The extracted song exceeds 512 MB.";
        std::string path(nameSize, '\0');
        if (!readManifest(path.data(), path.size()))
            return "Cannot read a stream file name.";
        if (!detail::validUtf8(path) || !addPath(paths, plan, path, false))
            return "Unsafe or conflicting stream file path.";
        plan.bytes += size;
        plan.hasChart |= path.find('/') == std::string::npos && endsWith(folded(path), ".osu");
        plan.files.push_back({std::move(path), 0, size, size, dword(record.data() + 6), 0, 0});
    }

    std::array<unsigned char, checksumSize> checksum{};
    if (remaining - checksum.size() != plan.bytes)
        return "Stream length does not match the manifest.";
    if (progress.cancelled() || !readExact(checksum.data(), checksum.size()) ||
        dword(checksum.data()) != crc)
        return "Invalid stream manifest checksum.";
    if (!plan.skin && !plan.hasChart)
        return "The archive has no .osu chart at its root.";
    return {};
}

std::string stageName(unsigned index)
{
    return std::string(stagePrefix) + std::to_string(index);
}

struct Stage
{
    std::string root;
    std::vector<std::string> directories;
    std::vector<std::string> files;

    bool create(const std::string& songs)
    {
        for (unsigned i = 0; i < maxStages; ++i) {
            auto path = child(songs, stageName(i));
            if (mkdir(path.c_str(), 0700) == 0) {
                root = std::move(path);
                return true;
            }
            if (errno != EEXIST)
                return false;
        }
        return false;
    }

    bool clean()
    {
        if (root.empty())
            return true;
        bool success = true;
        for (const auto& file : files)
            success &= unlink(file.c_str()) == 0;
        for (auto it = directories.rbegin(); it != directories.rend(); ++it)
            success &= rmdir(it->c_str()) == 0;
        success &= rmdir(root.c_str()) == 0;
        root.clear();
        return success;
    }

    ~Stage() { clean(); }
};

struct Extraction
{
    std::array<unsigned char, bufferSize> input;
    std::array<unsigned char, bufferSize> output;
    std::uint64_t completed = 0;
    std::uint64_t total;
    Progress& progress;

    Extraction(std::uint64_t total, Progress& progress) : total(total), progress(progress) {}

    void advance(std::size_t amount)
    {
        completed += amount;
        progress.completed = completed * (Progress::total - 1) / total;
    }

    bool entry(const ReadExact& readExact, FILE* target, const Entry& item)
    {
        std::uint32_t remaining = item.compressed;
        std::uint32_t written = 0;
        uLong crc = crc32(0, Z_NULL, 0);
        const auto write = [&](const unsigned char* bytes, std::size_t size) {
            if (progress.cancelled() || size > item.size - written ||
                std::fwrite(bytes, 1, size, target) != size)
                return false;
            crc = crc32(crc, bytes, size);
            written += size;
            advance(size);
            return true;
        };

        if (item.method == 0) {
            while (remaining && !progress.cancelled()) {
                const auto size = std::min<std::size_t>(input.size(), remaining);
                if (!readExact(input.data(), size) || !write(input.data(), size))
                    return false;
                remaining -= size;
            }
        } else {
            z_stream stream{};
            if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
                return false;
            bool ended = false;
            while (!progress.cancelled()) {
                if (!stream.avail_in && remaining) {
                    const auto size = std::min<std::size_t>(input.size(), remaining);
                    if (!readExact(input.data(), size))
                        break;
                    stream.next_in = input.data();
                    stream.avail_in = size;
                    remaining -= size;
                }
                const auto before = stream.avail_in;
                stream.next_out = output.data();
                stream.avail_out = output.size();
                const auto status = inflate(&stream, Z_NO_FLUSH);
                const auto size = output.size() - stream.avail_out;
                if ((status != Z_OK && status != Z_STREAM_END) || !write(output.data(), size))
                    break;
                if (status == Z_STREAM_END) {
                    ended = remaining == 0 && stream.avail_in == 0;
                    break;
                }
                if (!size && before == stream.avail_in)
                    break;
            }
            inflateEnd(&stream);
            if (!ended)
                return false;
        }
        return !progress.cancelled() && remaining == 0 && written == item.size && crc == item.crc;
    }
};

bool hasSpace([[maybe_unused]] const std::string& songs, [[maybe_unused]] const Plan* plan)
{
#ifdef __EMSCRIPTEN__
    // MEMFS has no SD reserve. The ZIP and expanded-size limits still apply.
    return true;
#else
    constexpr std::uint64_t freeSpaceReserve = 16 * 1024 * 1024;
    struct statvfs space{};
    if (statvfs(songs.c_str(), &space) != 0)
        return false;
    const std::uint64_t block = space.f_frsize ? space.f_frsize : space.f_bsize;
    if (!block)
        return false;
    std::uint64_t needed = (freeSpaceReserve + block - 1) / block;
    if (plan) {
        needed += plan->directories.size() + 1;
        for (const auto& file : plan->files)
            needed += (file.size + block - 1) / block;
    }
    return space.f_bavail >= needed;
#endif
}

bool stagedFileExists(const std::string& stage, const std::string& path, std::string* relative = nullptr)
{
    const auto prefix = stage + '/';
    if (path.compare(0, prefix.size(), prefix) != 0)
        return false;
    std::string_view name(path);
    name.remove_prefix(prefix.size());
    while (true) {
        const auto slash = name.find('/');
        const auto component = name.substr(0, slash);
        if (component != ".") {
            if (!safeComponent(component))
                return false;
            if (relative) {
                if (!relative->empty())
                    *relative += '/';
                *relative += component;
            }
        }
        if (slash == std::string_view::npos)
            break;
        name.remove_prefix(slash + 1);
    }
    struct stat info{};
    return files::status(path, info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0;
}

bool renameSong(const std::string& from, const std::string& to)
{
#ifdef __3DS__
    constexpr std::string_view device = "sdmc:";
    if (from.compare(0, device.size(), device) != 0 || to.compare(0, device.size(), device) != 0)
        return false;
    std::vector<std::uint16_t> source(from.size() + 1), destination(to.size() + 1);
    const auto convert = [device](const std::string& path, std::vector<std::uint16_t>& name) {
        return utf8_to_utf16(name.data(), reinterpret_cast<const std::uint8_t*>(path.c_str() + device.size()),
                            name.size() - 1);
    };
    const auto sourceSize = convert(from, source);
    const auto destinationSize = convert(to, destination);
    if (sourceSize < 0 || destinationSize < 0)
        return false;
    FS_Archive sd;
    if (R_FAILED(FSUSER_OpenArchive(&sd, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""))))
        return false;
    const FS_Path sourcePath{PATH_UTF16, static_cast<u32>((sourceSize + 1) * 2), source.data()};
    const FS_Path destinationPath{PATH_UTF16, static_cast<u32>((destinationSize + 1) * 2), destination.data()};
    // libctru's POSIX rename can delete an existing destination before retrying.
    const auto result = FSUSER_RenameDirectory(sd, sourcePath, sd, destinationPath);
    FSUSER_CloseArchive(sd);
    return R_SUCCEEDED(result);
#elif defined(__EMSCRIPTEN__)
    // The single-threaded importer checks the destination immediately before publishing.
    return std::rename(from.c_str(), to.c_str()) == 0;
#elif defined(__APPLE__)
    return renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0;
#elif defined(__linux__) && defined(SYS_renameat2)
    return syscall(SYS_renameat2, AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0;
#else
    return false;
#endif
}

Result failure(std::string message)
{
    return {Status::Failed, {}, std::move(message)};
}

Result cancelled()
{
    return {Status::Cancelled, {}, "Import cancelled."};
}

Result destinationStatus(const std::string& songs, const std::string& name, bool skin)
{
    const char* exists = skin ? "This skin is already installed." : "The song folder already exists.";
    const auto path = child(songs, name);
    struct stat info{};
    if (files::status(path, info) == 0)
        return {Status::Duplicate, path, exists};
    if (errno != ENOENT)
        return failure(skin ? "Cannot check the skin destination." : "Cannot check the song destination.");

    // Mirror FAT's ASCII case aliases on case-sensitive host filesystems.
    const auto key = folded(name);
    std::string existing;
    const bool read = files::entries(songs, [&](std::string_view item) {
        if (folded(item) == key)
            existing = item;
        return existing.empty();
    });
    if (!existing.empty())
        return {Status::Duplicate, child(songs, existing), exists};
    return read ? Result{Status::Imported, path, {}} : failure(skin ? "Cannot read the Skins directory." : "Cannot read the Songs directory.");
}

Result extract(FILE* zip, const ReadExact& readExact, const Plan& plan, const std::string& songs,
               const std::string& name, Progress& progress, Stage& stage, SongMetadata* metadata)
{
    if (progress.cancelled())
        return cancelled();
    if (!hasSpace(songs, &plan))
        return failure(plan.skin ? "Cannot verify enough free space for the skin and 16 MB reserve." :
                                   "Cannot verify enough free space for the song and 16 MB reserve.");
    stage.directories.reserve(plan.directories.size());
    stage.files.reserve(plan.files.size());
    if (!stage.create(songs))
        return failure(plan.skin ? "Cannot create a staging folder in Skins." : "Cannot create a staging folder in Songs.");
    progress.phase = Phase::Extracting;
    for (const auto& directory : plan.directories) {
        if (progress.cancelled())
            return cancelled();
        auto path = child(stage.root, directory);
        if (mkdir(path.c_str(), 0777) != 0)
            return failure("Cannot create archive directory " + directory + ".");
        stage.directories.push_back(std::move(path));
    }

    auto extraction = std::make_unique<Extraction>(plan.bytes + plan.files.size(), progress);
    for (const auto& item : plan.files) {
        if (progress.cancelled())
            return cancelled();
        auto path = child(stage.root, item.name);
        const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (fd < 0)
            return failure("Cannot create archive file " + item.name + ".");
        stage.files.push_back(std::move(path));
        auto target = fdopen(fd, "wb");
        if (!target) {
            close(fd);
            return failure("Cannot open archive output " + item.name + ".");
        }
        const bool valid = (!zip || std::fseek(zip, item.data, SEEK_SET) == 0) &&
            extraction->entry(readExact, target, item);
        const bool closed = std::fclose(target) == 0;
        if (progress.cancelled())
            return cancelled();
        if (!valid || !closed)
            return failure("Cannot extract or verify archive file " + item.name + ".");
        extraction->advance(1);
    }

    progress.phase = Phase::Publishing;
    SongMetadata summary;
    for (const auto& item : plan.files) {
        if (progress.cancelled())
            return cancelled();
        if (item.name.find('/') != std::string::npos || !practice::extension(item.name, ".osu"))
            continue;
        practice::Beatmap map;
        if (!map.load(child(stage.root, item.name), false) || !stagedFileExists(stage.root, map.audio))
            continue;
        ++summary.chartCount;
        if (!metadata)
            break;
        if (summary.chartCount == 1) {
            summary.title = std::move(map.title);
            summary.artist = std::move(map.artist);
        }
        std::string artwork;
        if (stagedFileExists(stage.root, map.background, &artwork))
            summary.artworkPaths.push_back(std::move(artwork));
        std::string video;
        if (stagedFileExists(stage.root, map.video, &video))
            summary.videoPaths.push_back(std::move(video));
    }
    practice::Skin skin;
    if (plan.skin ? !skin.load(stage.root) : !summary.chartCount)
        return failure(plan.skin ? "The skin has no images CircleClick can use." :
                       "The archive has no supported osu!standard chart with audio.");
    if (plan.skin) {
        summary.title = std::move(skin.config.name);
        summary.artist = std::move(skin.config.author);
    }

#if !defined(__3DS__) && !defined(__EMSCRIPTEN__)
    static std::mutex publishMutex;
    const std::lock_guard<std::mutex> lock(publishMutex);
#endif
    auto destination = destinationStatus(songs, name, plan.skin);
    if (progress.cancelled())
        return cancelled();
    if (destination.status != Status::Imported)
        return destination;
    if (!hasSpace(songs, nullptr))
        return failure("Cannot verify the 16 MB free space reserve.");
    if (progress.cancelled())
        return cancelled();
    if (!renameSong(stage.root, destination.songDirectory)) {
        destination = destinationStatus(songs, name, plan.skin);
        return destination.status == Status::Duplicate ? destination :
               failure(plan.skin ? "Cannot publish the staged skin." : "Cannot publish the staged song.");
    }
    stage.root.clear();
    if (metadata) {
        for (auto paths : {&summary.artworkPaths, &summary.videoPaths}) {
            std::sort(paths->begin(), paths->end());
            paths->erase(std::unique(paths->begin(), paths->end()), paths->end());
        }
        *metadata = std::move(summary);
    }
    progress.completed = Progress::total;
    return destination;
}

Result extractAndClean(FILE* zip, const ReadExact& readExact, const Plan& plan, const std::string& songs,
                       const std::string& name, Progress& progress, SongMetadata* metadata)
{
    Stage stage;
    auto result = extract(zip, readExact, plan, songs, name, progress, stage, metadata);
    if (!stage.clean())
        result.message += " Could not remove the staging folder.";
    return result;
}

Result runImport(const std::string& archive, const std::string& songs, const Options& options,
                 Progress& progress, SongMetadata* metadata)
{
    if (progress.cancelled())
        return cancelled();
    const auto filename = archive.substr(archive.find_last_of('/') + 1);
    const bool skin = isSkin(filename);
    if (!skin && !endsWith(folded(filename), ".osz"))
        return failure("Select an .osz or .osk archive.");
    const auto name = filename.substr(0, filename.size() - 4);
    if (!safeComponent(name) || name.front() == '.')
        return failure("The archive name cannot be used as a folder name.");
    struct stat info{};
    if (files::status(archive, info) != 0 || !S_ISREG(info.st_mode))
        return failure("Cannot open the archive.");
    if (!files::ensureDirectory(songs))
        return failure(skin ? "Cannot create or open the Skins directory." : "Cannot create or open the Songs directory.");
    const auto destination = destinationStatus(songs, name, skin);
    if (destination.status != Status::Imported)
        return destination;

    files::File file(std::fopen(archive.c_str(), "rb"));
    if (!file)
        return failure("Cannot open the archive.");
    Plan plan;
    plan.skin = skin;
    const auto error = inspect(file.get(), options, progress, plan);
    if (progress.cancelled())
        return cancelled();
    if (!error.empty())
        return failure(error);

    const auto readExact = [&](void* bytes, std::size_t size) {
        return std::fread(bytes, 1, size, file.get()) == size;
    };
    return extractAndClean(file.get(), readExact, plan, songs, name, progress, metadata);
}

Result runStream(const std::string& archiveName, const std::string& songs, std::uint64_t length,
                 const ReadExact& readExact, Progress& progress)
{
    if (progress.cancelled())
        return cancelled();
    const bool skin = isSkin(archiveName);
    if (!skin && !endsWith(folded(archiveName), ".osz"))
        return failure("Select an .osz or .osk archive.");
    const auto name = archiveName.substr(0, archiveName.size() - 4);
    if (!safeComponent(name) || name.front() == '.' || !detail::validUtf8(name))
        return failure("The archive name cannot be used as a folder name.");
    if (!files::ensureDirectory(songs))
        return failure(skin ? "Cannot create or open the Skins directory." : "Cannot create or open the Songs directory.");
    const auto destination = destinationStatus(songs, name, skin);
    if (progress.cancelled())
        return cancelled();
    if (destination.status != Status::Imported)
        return destination;

    Plan plan;
    plan.skin = skin;
    const auto error = inspectStream(length, readExact, progress, plan);
    if (progress.cancelled())
        return cancelled();
    if (!error.empty())
        return failure(error);
    return extractAndClean(nullptr, readExact, plan, songs, name, progress, nullptr);
}
}

bool isStagingFolder(std::string_view name)
{
    if (name.substr(0, stagePrefix.size()) != stagePrefix)
        return false;
    unsigned index = 0;
    const auto digits = name.substr(stagePrefix.size());
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), index);
    // Comparing the whole name also rejects leading zeros and trailing characters.
    return parsed.ec == std::errc{} && index < maxStages && name == stageName(index);
}

bool isSkin(std::string_view archive)
{
    return endsWith(folded(archive), ".osk");
}

ArchiveList scanArchives(const std::string& importDirectory)
{
    if (!files::ensureDirectory(importDirectory))
        return {{}, "Cannot create or open the Import directory."};
    ArchiveList result;
    const bool read = files::entries(importDirectory, [&](std::string_view name) {
        if (endsWith(folded(name), ".osz") || isSkin(name)) {
            auto path = child(importDirectory, std::string(name));
            if (files::kind(path) == files::Kind::File)
                result.paths.push_back(std::move(path));
        }
        return true;
    });
    if (!read)
        return {{}, "Cannot read the Import directory."};
    std::sort(result.paths.begin(), result.paths.end());
    return result;
}

Result importArchive(const std::string& archivePath, const std::string& songsDirectory,
                     const Options& options, Progress& progress, SongMetadata* metadata)
{
    if (metadata)
        *metadata = {};
    progress.completed = 0;
    progress.phase = Phase::Inspecting;
    auto result = runImport(archivePath, songsDirectory, options, progress, metadata);
    progress.phase = Phase::Finished;
    return result;
}

Result importStream(const std::string& archiveName, const std::string& songsDirectory,
                    std::uint64_t length, const std::function<bool(void*, std::size_t)>& readExact,
                    Progress& progress)
{
    progress.completed = 0;
    progress.phase = Phase::Inspecting;
    auto result = runStream(archiveName, songsDirectory, length, readExact, progress);
    progress.phase = Phase::Finished;
    return result;
}
}
