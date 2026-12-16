#include "wireless/Library.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "core/Storage.hpp"
#include "graphics/ArtworkCache.hpp"
#include "storage/Import.hpp"

#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <map>
#include <optional>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace wireless {
namespace {

using Fields = std::map<std::string, std::string>;
using Issue = practice::StorageChart::Issue;

enum class File { Missing, Directory, Regular, Other };

File inspect(const std::string& path, struct stat* result = nullptr)
{
    struct stat info{};
#ifdef __3DS__
    const int status = stat(path.c_str(), &info);
#else
    const int status = lstat(path.c_str(), &info);
#endif
    if (status)
        return errno == ENOENT ? File::Missing : File::Other;
    if (result)
        *result = info;
    if (S_ISDIR(info.st_mode))
        return File::Directory;
    return S_ISREG(info.st_mode) ? File::Regular : File::Other;
}

template<class Visit>
bool entries(const std::string& directory, Visit visit)
{
    auto dir = opendir(directory.c_str());
    if (!dir)
        return false;
    bool ok = true;
    for (;;) {
        errno = 0;
        auto entry = readdir(dir);
        if (!entry) {
            ok = errno == 0;
            break;
        }
        if (!visit(std::string_view(entry->d_name)))
            break;
    }
    return closedir(dir) == 0 && ok;
}

bool listed(const std::string& directory, const std::string& id)
{
    if (inspect(directory) != File::Directory)
        return false;
    bool found = false;
    return entries(directory, [&](std::string_view name) { return !(found = name == id); }) && found;
}

std::size_t utf8Width(std::string_view value)
{
    const auto first = static_cast<unsigned char>(value.front());
    if (first < 0x80)
        return 1;
    if (first < 0xc2 || first > 0xf4)
        return 0;
    const std::size_t width = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    if (value.size() < width)
        return 0;
    const auto second = static_cast<unsigned char>(value[1]);
    if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second >= 0xa0) ||
        (first == 0xf0 && second < 0x90) || (first == 0xf4 && second >= 0x90))
        return 0;
    for (std::size_t i = 1; i < width; ++i)
        if ((static_cast<unsigned char>(value[i]) & 0xc0) != 0x80)
            return 0;
    return width;
}

bool idComponent(std::string_view name)
{
    if (name.empty() || name == "." || name == ".." || name.find_first_of("/\\:") != name.npos)
        return false;
    while (!name.empty()) {
        const auto width = utf8Width(name);
        if (!width || static_cast<unsigned char>(name.front()) < 32 || name.front() == 127)
            return false;
        name.remove_prefix(width);
    }
    return true;
}

std::string quoted(std::string_view value)
{
    constexpr char hex[] = "0123456789abcdef";
    std::string json = "\"";
    while (!value.empty()) {
        const auto ch = static_cast<unsigned char>(value.front());
        const auto width = utf8Width(value);
        if (!width) {
            json += "\\ufffd";
        } else if (ch < 32) {
            json += "\\u00";
            json += hex[ch >> 4];
            json += hex[ch & 15];
        } else {
            if (ch == '"' || ch == '\\')
                json += '\\';
            json.append(value.substr(0, width));
        }
        value.remove_prefix(width ? width : 1);
    }
    return json + '"';
}

Response error(int status, const std::string& message)
{
    return {status, "{\"error\":" + quoted(message) + "}", {}};
}

Response ok()
{
    return {200, "{\"ok\":true}", {}};
}

int digit(char ch)
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'a' && ch <= 'f')
        return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F')
        return ch - 'A' + 10;
    return -1;
}

bool decode(std::string_view encoded, std::string& out, bool form)
{
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        const auto ch = encoded[i];
        if (ch != '%') {
            out += (form && ch == '+') ? ' ' : ch;
        } else {
            if (encoded.size() - i < 3)
                return false;
            const int high = digit(encoded[i + 1]), low = digit(encoded[i + 2]);
            if (high < 0 || low < 0)
                return false;
            out += static_cast<char>(high * 16 + low);
            i += 2;
        }
    }
    return true;
}

std::optional<Fields> fields(std::string_view encoded, bool form = false)
{
    Fields result;
    while (!encoded.empty()) {
        const auto end = encoded.find('&');
        const auto pair = encoded.substr(0, end);
        const auto equal = pair.find('=');
        std::string key, value;
        if (equal == pair.npos || !decode(pair.substr(0, equal), key, form) ||
            !decode(pair.substr(equal + 1), value, form) || !result.emplace(key, value).second)
            return std::nullopt;
        if (end == encoded.npos)
            break;
        encoded.remove_prefix(end + 1);
    }
    return result;
}

const std::string& field(const Fields& values, const char* key)
{
    static const std::string blank;
    const auto found = values.find(key);
    return found == values.end() ? blank : found->second;
}

// Beatmap paths are prefixed with the chart's folder. Check every remaining component
// before using the path so nested artwork and audio cannot resolve through symlinks.
bool localAsset(const std::string& folder, const std::string& asset)
{
    const auto prefix = folder + "/";
    if (asset.compare(0, prefix.size(), prefix))
        return false;
    auto path = folder;
    auto relative = std::string_view(asset).substr(prefix.size());
    for (;;) {
        const auto separator = relative.find('/');
        const auto part = relative.substr(0, separator);
        const bool parent = part.substr(0, 2) == ".." && part.find_first_not_of(' ', 2) == part.npos;
        if (parent || part.find_first_of("\\:") != part.npos)
            return false;
        if (!part.empty() && part != ".") {
            path += '/';
            path.append(part);
            struct stat info{};
            const auto kind = inspect(path, &info);
            if (separator == relative.npos)
                return kind == File::Regular && info.st_size > 0;
            if (kind != File::Directory)
                return false;
        } else if (separator == relative.npos) {
            return false;
        }
        relative.remove_prefix(separator + 1);
    }
}

const char* imageType(const std::string& path)
{
    if (practice::extension(path, ".jpg") || practice::extension(path, ".jpeg"))
        return "image/jpeg";
    if (practice::extension(path, ".png"))
        return "image/png";
    return nullptr;
}

const char* chartIssue(Issue issue)
{
    switch (issue) {
    case Issue::Invalid: return "Invalid or unsupported chart";
    case Issue::MissingAudio: return "Audio missing or empty";
    case Issue::None: return "";
    }
    return "";
}

bool chartId(const std::string& name)
{
    return idComponent(name) && name.front() != '.' && practice::extension(name, ".osu");
}

bool archiveId(const std::string& name)
{
    return idComponent(name) && practice::extension(name, ".osz");
}

std::string describeSong(const std::string& songs, const practice::StorageFolder& song)
{
    const auto folder = songs + "/" + song.name;
    std::string charts, title, artist;
    bool art = false, playable = false;
    for (const auto& chart : song.charts) {
        if (!chartId(chart.file))
            continue;
        practice::Beatmap map;
        const auto path = folder + "/" + chart.file;
        if (inspect(path) == File::Regular)
            map.load(path, false);
        auto issue = chart.issue;
        if (issue == Issue::None && !localAsset(folder, map.audio))
            issue = Issue::MissingAudio;
        if (!playable) {
            if (!map.title.empty())
                title = map.title;
            if (!map.artist.empty())
                artist = map.artist;
            playable = issue == Issue::None;
        }
        art = art || (imageType(map.background) && localAsset(folder, map.background));
        if (!charts.empty())
            charts += ',';
        charts += "{\"id\":" + quoted(chart.file) + ",\"name\":" + quoted(chart.name) +
                  ",\"bytes\":" + std::to_string(chart.bytes) + ",\"issue\":" + quoted(chartIssue(issue)) + "}";
    }
    return "{\"id\":" + quoted(song.name) + ",\"title\":" + quoted(title.empty() ? song.name : title) +
           ",\"artist\":" + quoted(artist) + ",\"bytes\":" + std::to_string(song.bytes) +
           ",\"art\":" + (art ? "true" : "false") + ",\"charts\":[" + charts + "]}";
}

Response library(const std::string& root, const std::atomic<bool>& stop)
{
    practice::Storage storage(root);
    if (!storage.scan())
        return error(500, "Cannot read the Songs directory.");
    std::string json = "{\"songs\":[";
    const auto songs = root + "/Songs";
    bool first = true;
    for (const auto& song : storage.folders) {
        if (stop)
            return error(503, "Wireless library stopped.");
        if (!idComponent(song.name))
            continue;
        if (!first)
            json += ',';
        json += describeSong(songs, song);
        first = false;
    }
    json += "],\"archives\":[";
    const auto inbox = root + "/Import";
    if (inspect(inbox) == File::Directory) {
        const auto archives = Import::scanArchives(inbox);
        if (!archives.error.empty())
            return error(500, archives.error);
        first = true;
        for (const auto& path : archives.paths) {
            const auto name = path.substr(inbox.size() + 1);
            struct stat info{};
            if (!archiveId(name) || inspect(path, &info) != File::Regular)
                continue;
            if (!first)
                json += ',';
            json += "{\"id\":" + quoted(name) + ",\"bytes\":" + std::to_string(info.st_size) + "}";
            first = false;
        }
    }
    const auto usage = storage.usage();
    json += "],\"usage\":{\"songs\":" + std::to_string(usage.songs) +
            ",\"cache\":" + std::to_string(usage.cache) + ",\"settings\":" + std::to_string(usage.settings) +
            ",\"scores\":" + std::to_string(usage.scores) + ",\"archives\":" + std::to_string(usage.archives) +
            ",\"free\":" + std::to_string(usage.free) + "}}";
    return {200, std::move(json), {}};
}

Response artwork(const std::string& root, const Fields& args, const std::atomic<bool>& stop)
{
    const auto& id = field(args, "song");
    if (args.size() != 1 || !idComponent(id) || id.front() == '.')
        return error(400, "Invalid song ID.");
    const auto songs = root + "/Songs";
    const auto folder = songs + "/" + id;
    if (!listed(songs, id) || inspect(folder) != File::Directory)
        return error(404, "Song not found.");
    Response result = error(404, "Artwork not found.");
    const bool read = entries(folder, [&](std::string_view name) {
        if (stop)
            return false;
        const std::string chart(name);
        const auto path = folder + "/" + chart;
        if (!chartId(chart) || inspect(path) != File::Regular)
            return true;
        practice::Beatmap map;
        map.load(path, false);
        const auto type = imageType(map.background);
        if (!type || !localAsset(folder, map.background))
            return true;
        result = {200, {}, std::move(map.background), type};
        return false;
    });
    if (stop)
        return error(503, "Wireless library stopped.");
    return read ? result : error(500, "Cannot read the song folder.");
}

Response clearCache(const std::string& root)
{
    const auto cache = root + "/cache";
    const auto parent = inspect(cache);
    if (parent == File::Missing)
        return ok();
    if (parent != File::Directory)
        return error(500, "Cannot open the cache directory.");
    practice::ArtworkCache artwork(root);
    return artwork.manage(0, true, {}) ? ok() : error(500, "Cannot clear the artwork cache.");
}

Response remove(const std::string& root, const Fields& args)
{
    const auto& kind = field(args, "kind");
    if (kind == "cache" && args.size() == 1)
        return clearCache(root);
    if (kind == "archive" && args.size() == 2) {
        const auto& id = field(args, "archive");
        if (!archiveId(id))
            return error(400, "Invalid archive ID.");
        const auto inbox = root + "/Import";
        const auto path = inbox + "/" + id;
        if (!listed(inbox, id) || inspect(path) != File::Regular)
            return error(404, "Archive not found.");
        return !unlink(path.c_str()) ? ok() : error(500, "Cannot delete the archive.");
    }
    if ((kind == "song" && args.size() == 2) || (kind == "chart" && args.size() == 3)) {
        const auto& song = field(args, "song");
        const auto& chart = field(args, "chart");
        if (!idComponent(song) || song.front() == '.' || (kind == "chart" && !chartId(chart)))
            return error(400, "Invalid song or chart ID.");
        const auto songs = root + "/Songs";
        const auto folder = songs + "/" + song;
        if (!listed(songs, song) || inspect(folder) != File::Directory)
            return error(404, "Song not found.");
        practice::Storage storage(root);
        if (kind == "song")
            return storage.removeFolder(song) ? ok() : error(500, "Cannot delete the song.");
        if (!listed(folder, chart) || inspect(folder + "/" + chart) != File::Regular)
            return error(404, "Chart not found.");
        return storage.removeChart(song, chart) ? ok() : error(500, "Cannot delete the chart.");
    }
    return error(400, "Invalid deletion request.");
}

struct Upload {
    std::string path, directory;

    ~Upload()
    {
        unlink(path.c_str());
        if (!directory.empty())
            rmdir(directory.c_str());
    }

    bool nameArchive(const std::string& staging, const std::string& name)
    {
        // Claim a private staging directory so rename cannot replace a stale file,
        // including when the requested basename is upload.osz itself.
        for (int index = 0; index < 100; ++index) {
            auto candidate = staging + "/.install-" + std::to_string(index);
            if (mkdir(candidate.c_str(), 0700) == 0) {
                directory = std::move(candidate);
                auto archive = directory + "/" + name;
                if (std::rename(path.c_str(), archive.c_str()) != 0)
                    return false;
                path = std::move(archive);
                return true;
            }
            if (errno != EEXIST)
                return false;
        }
        return false;
    }
};

Response install(const std::string& root, const std::string& requestRoot, std::string_view query,
                 const std::string& body, const std::atomic<bool>& stop)
{
    const auto staging = root + "/.wireless";
    const auto source = staging + "/upload.osz";
    if (body != requestRoot + "/.wireless/upload.osz" ||
        inspect(staging) != File::Directory || inspect(source) != File::Regular)
        return error(400, "Staged upload is missing.");
    Upload upload{source, {}};
    const auto args = fields(query);
    const auto name = args ? field(*args, "name") : std::string{};
    if (!args || args->size() != 1 || name.size() <= 4 || name.size() > 255 ||
        !archiveId(name) || name.front() == '.' || name.find_first_of("<>\"|?*") != name.npos ||
        name[name.size() - 5] == '.' || name[name.size() - 5] == ' ')
        return error(400, "Invalid .osz filename.");
    const auto songs = root + "/Songs";
    const auto location = inspect(songs);
    if (location != File::Directory && location != File::Missing)
        return error(500, "Cannot open the Songs directory.");
    if (stop)
        return error(503, "Wireless library stopped.");
    if (!upload.nameArchive(staging, name))
        return error(500, "Cannot stage the archive for import.");
    Import::Progress progress;
    progress.sessionStop = &stop;
    const auto result = Import::importArchive(upload.path, songs, {}, progress);
    switch (result.status) {
    case Import::Status::Imported: return ok();
    case Import::Status::Duplicate: return error(409, result.message);
    case Import::Status::Cancelled: return error(503, result.message);
    case Import::Status::Failed: return error(422, result.message);
    }
    return error(500, "Cannot import the archive.");
}

}

Response handle(const std::string& root, const std::string& method, const std::string& target,
                const std::string& body, std::atomic<bool>& stop)
{
    if (root.empty() || root.find('\0') != root.npos)
        return error(500, "Cannot open library storage.");
    const auto last = root.find_last_not_of('/');
    const auto base = last == root.npos ? "/" : root.substr(0, last + 1);
    if (inspect(base) != File::Directory)
        return error(500, "Cannot open library storage.");
    const std::string_view raw(target);
    const auto split = raw.find('?');
    const auto path = raw.substr(0, split);
    const auto query = split == raw.npos ? std::string_view{} : raw.substr(split + 1);
    if (path == "/api/install")
        return method == "POST" ? install(base, root, query, body, stop) : error(405, "Use POST.");
    if (stop)
        return error(503, "Wireless library stopped.");
    if (path == "/api/library" || path == "/api/art") {
        if (method != "GET")
            return error(405, "Use GET.");
        if (path == "/api/library")
            return query.empty() ? library(base, stop) : error(400, "Unexpected library parameters.");
        const auto args = fields(query);
        return args ? artwork(base, *args, stop) : error(400, "Invalid artwork parameters.");
    }
    if (path == "/api/delete") {
        if (method != "POST")
            return error(405, "Use POST.");
        const auto args = fields(body, true);
        return args && query.empty() ? remove(base, *args) : error(400, "Invalid deletion parameters.");
    }
    return error(404, "Endpoint not found.");
}

}
