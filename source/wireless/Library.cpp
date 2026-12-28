#include "wireless/Library.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "storage/ChartIndex.hpp"
#include "storage/Storage.hpp"
#include "graphics/ArtworkCache.hpp"
#include "storage/Files.hpp"
#include "storage/Import.hpp"
#include "storage/Players.hpp"
#include "storage/Skins.hpp"

#include <cstdio>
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

bool listed(const std::string& directory, const std::string& id)
{
    if (files::kind(directory) != files::Kind::Directory)
        return false;
    bool found = false;
    return files::entries(directory, [&](std::string_view name) { return !(found = name == id); }) && found;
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
            const auto kind = files::kind(path, &info);
            if (separator == relative.npos)
                return kind == files::Kind::File && info.st_size > 0;
            if (kind != files::Kind::Directory)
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
    return idComponent(name) && (practice::extension(name, ".osz") || Import::isSkin(name));
}

std::string describeSong(const std::string& songs, const practice::StorageFolder& song)
{
    const auto folder = songs + "/" + song.name;
    std::string charts, title, artist;
    bool art = false, playable = false;
    // Looking a file up is slow on the console. Most were seen in the folder listing, and
    // difficulties usually share the rest.
    std::map<std::string, bool> assets;
    for (const auto& file : song.media)
        assets.emplace(folder + "/" + file, true);
    const auto present = [&](const std::string& path) {
        const auto [found, added] = assets.try_emplace(path);
        if (added)
            found->second = localAsset(folder, path);
        return found->second;
    };
    for (const auto& chart : song.charts) {
        if (!chartId(chart.file))
            continue;
        auto issue = chart.issue;
        // The chart may come from the index, so check the audio as it is now.
        if (issue != Issue::Invalid)
            issue = present(chart.audio) ? Issue::None : Issue::MissingAudio;
        if (!playable) {
            if (!chart.title.empty())
                title = chart.title;
            if (!chart.artist.empty())
                artist = chart.artist;
            playable = issue == Issue::None;
        }
        art = art || (imageType(chart.background) && present(chart.background));
        if (!charts.empty())
            charts += ',';
        charts += "{\"id\":" + quoted(chart.file) + ",\"name\":" + quoted(chart.name) +
                  ",\"bytes\":" + std::to_string(chart.bytes) + ",\"issue\":" + quoted(chartIssue(issue)) + "}";
    }
    return "{\"id\":" + quoted(song.name) + ",\"title\":" + quoted(title.empty() ? song.name : title) +
           ",\"artist\":" + quoted(artist) + ",\"bytes\":" + std::to_string(song.bytes) +
           ",\"art\":" + (art ? "true" : "false") + ",\"charts\":[" + charts + "]}";
}

Response library(const std::string& root, practice::ChartIndex& charts, const std::atomic<bool>& stop)
{
    practice::Storage storage(root);
    if (!storage.scan(&charts))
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
    json += "],\"skins\":[";
    first = true;
    for (const auto& name : practice::listSkins(root + "/Skins")) {
        if (!idComponent(name))
            continue;
        if (!first)
            json += ',';
        json += quoted(name);
        first = false;
    }
    json += "],\"archives\":[";
    const auto inbox = root + "/Import";
    if (files::kind(inbox) == files::Kind::Directory) {
        const auto archives = Import::scanArchives(inbox);
        if (!archives.error.empty())
            return error(500, archives.error);
        first = true;
        for (const auto& path : archives.paths) {
            const auto name = path.substr(inbox.size() + 1);
            struct stat info{};
            if (!archiveId(name) || files::kind(path, &info) != files::Kind::File)
                continue;
            if (!first)
                json += ',';
            json += "{\"id\":" + quoted(name) + ",\"bytes\":" + std::to_string(info.st_size) + "}";
            first = false;
        }
    }
    practice::Players players(root);
    const auto usage = storage.usage(players.directory(players.last()), storage.songBytes);
    json += "],\"usage\":{\"songs\":" + std::to_string(usage.songs) +
            ",\"skins\":" + std::to_string(usage.skins) + ",\"cache\":" + std::to_string(usage.cache) + ",\"settings\":" + std::to_string(usage.settings) +
            ",\"scores\":" + std::to_string(usage.scores) + ",\"archives\":" + std::to_string(usage.archives) +
            ",\"free\":" + std::to_string(usage.free) + "}}";
    return {200, std::move(json), {}};
}

Response artwork(const std::string& root, const Fields& args, practice::ChartIndex& charts,
                 const std::atomic<bool>& stop)
{
    const auto& id = field(args, "song");
    if (args.size() != 1 || !idComponent(id) || id.front() == '.')
        return error(400, "Invalid song ID.");
    const auto songs = root + "/Songs";
    const auto folder = songs + "/" + id;
    if (!listed(songs, id) || files::kind(folder) != files::Kind::Directory)
        return error(404, "Song not found.");
    Response result = error(404, "Artwork not found.");
    const bool read = files::list(folder, [&](const files::Entry& entry) {
        if (stop)
            return false;
        const std::string chart(entry.name);
        if (!chartId(chart) || entry.kind != files::Kind::File)
            return true;
        std::string background;
        if (const auto* known = charts.find(id, chart, entry.bytes)) {
            background = known->background;
        } else {
            practice::Beatmap map;
            map.load(folder + "/" + chart, false);
            background = std::move(map.background);
        }
        const auto type = imageType(background);
        if (!type || !localAsset(folder, background))
            return true;
        result = {200, {}, std::move(background), type};
        return false;
    });
    if (stop)
        return error(503, "Wireless library stopped.");
    return read ? result : error(500, "Cannot read the song folder.");
}

Response clearCache(const std::string& root)
{
    const auto cache = root + "/cache";
    const auto parent = files::kind(cache);
    if (parent == files::Kind::Missing)
        return ok();
    if (parent != files::Kind::Directory)
        return error(500, "Cannot open the cache directory.");
    practice::ArtworkCache artwork(root);
    return artwork.manage(0, true, {}) ? ok() : error(500, "Cannot clear the artwork cache.");
}

Response remove(const std::string& root, const Fields& args, practice::ChartIndex& charts)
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
        if (!listed(inbox, id) || files::kind(path) != files::Kind::File)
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
        if (!listed(songs, song) || files::kind(folder) != files::Kind::Directory)
            return error(404, "Song not found.");
        practice::Storage storage(root);
        charts.forget(song);
        if (kind == "song")
            return storage.removeFolder(song) ? ok() : error(500, "Cannot delete the song.");
        if (!listed(folder, chart) || files::kind(folder + "/" + chart) != files::Kind::File)
            return error(404, "Chart not found.");
        return storage.removeChart(song, chart) ? ok() : error(500, "Cannot delete the chart.");
    }
    return error(400, "Invalid deletion request.");
}

std::string libraryRoot(const std::string& root)
{
    if (root.empty() || root.find('\0') != root.npos)
        return {};
    const auto last = root.find_last_not_of('/');
    const auto base = last == root.npos ? "/" : root.substr(0, last + 1);
    return files::kind(base) == files::Kind::Directory ? base : std::string{};
}

}

Response installStream(const std::string& root, const std::string& target, std::uint64_t length,
                       const std::function<bool(void*, std::size_t)>& readExact, std::atomic<bool>& stop)
{
    const auto base = libraryRoot(root);
    if (base.empty())
        return error(500, "Cannot open library storage.");
    constexpr std::string_view prefix = "/api/install?";
    if (target.compare(0, prefix.size(), prefix) != 0)
        return error(400, "Expected an .osz or .osk filename.");
    const auto query = std::string_view(target).substr(prefix.size());
    const auto args = fields(query);
    const auto name = args ? field(*args, "name") : std::string{};
    if (!args || args->size() != 1 || name.size() <= 4 || name.size() > 255 ||
        !archiveId(name) || name.front() == '.' || name.find_first_of("<>\"|?*") != name.npos ||
        name[name.size() - 5] == '.' || name[name.size() - 5] == ' ')
        return error(400, "Invalid .osz or .osk filename.");
    const bool skin = Import::isSkin(name);
    const auto directory = base + (skin ? "/Skins" : "/Songs");
    const auto location = files::kind(directory);
    if (location != files::Kind::Directory && location != files::Kind::Missing)
        return error(500, skin ? "Cannot open the Skins directory." : "Cannot open the Songs directory.");
    if (stop)
        return error(503, "Wireless library stopped.");
    Import::Progress progress;
    progress.sessionStop = &stop;
    const auto result = Import::importStream(name, directory, length, readExact, progress);
    switch (result.status) {
    case Import::Status::Imported: return ok();
    case Import::Status::Duplicate: return error(409, result.message);
    case Import::Status::Cancelled: return error(503, result.message);
    case Import::Status::Failed: return error(422, result.message);
    }
    return error(500, "Cannot import the archive.");
}

Response handle(const std::string& root, const std::string& method, const std::string& target,
                const std::string& body, practice::ChartIndex& charts, std::atomic<bool>& stop)
{
    const auto base = libraryRoot(root);
    if (base.empty())
        return error(500, "Cannot open library storage.");
    const std::string_view raw(target);
    const auto split = raw.find('?');
    const auto path = raw.substr(0, split);
    const auto query = split == raw.npos ? std::string_view{} : raw.substr(split + 1);
    if (path == "/api/install")
        return error(405, "Use a streaming POST.");
    if (stop)
        return error(503, "Wireless library stopped.");
    if (path == "/api/library" || path == "/api/art") {
        if (method != "GET")
            return error(405, "Use GET.");
        if (path == "/api/library")
            return query.empty() ? library(base, charts, stop) : error(400, "Unexpected library parameters.");
        const auto args = fields(query);
        return args ? artwork(base, *args, charts, stop) : error(400, "Invalid artwork parameters.");
    }
    if (path == "/api/delete") {
        if (method != "POST")
            return error(405, "Use POST.");
        const auto args = fields(body, true);
        return args && query.empty() ? remove(base, *args, charts) : error(400, "Invalid deletion parameters.");
    }
    return error(404, "Endpoint not found.");
}

}
