#include "storage/Import.hpp"
#include "storage/ImportText.hpp"

#include <string_view>

namespace
{
void appendString(std::string& json, std::string_view value)
{
    constexpr char hex[] = "0123456789abcdef";
    json += '"';
    while (!value.empty()) {
        const auto ch = static_cast<unsigned char>(value.front());
        const auto width = Import::detail::utf8Width(value);
        if (!width) {
            json += "\\ufffd";
        } else if (ch < 0x20) {
            json += "\\u00";
            json += hex[ch >> 4];
            json += hex[ch & 0xf];
        } else {
            if (ch == '"' || ch == '\\')
                json += '\\';
            json.append(value.substr(0, width));
        }
        value.remove_prefix(width ? width : 1);
    }
    json += '"';
}

std::string error(std::string_view message)
{
    std::string json = "{\"error\":";
    appendString(json, message);
    return json + '}';
}
}

extern "C" const char* cc_prepare(
    const char* archivePath, const char* songsDirectory, int skipVideo, int skipStoryboard)
{
    static std::string json;
    if (!archivePath || archivePath[0] != '/' || !songsDirectory || songsDirectory[0] != '/') {
        json = error("Use absolute paths for the archive and output directory.");
        return json.c_str();
    }

    Import::Progress progress;
    Import::SongMetadata metadata;
    const Import::Options options{skipVideo != 0, skipStoryboard != 0};
    const auto result = Import::importArchive(archivePath, songsDirectory, options, progress, &metadata);
    if (result.status != Import::Status::Imported) {
        json = error(result.message);
        return json.c_str();
    }

    json = "{\"songDirectory\":";
    appendString(json, result.songDirectory);
    json += ",\"title\":";
    appendString(json, metadata.title);
    json += ",\"artist\":";
    appendString(json, metadata.artist);
    json += ",\"chartCount\":" + std::to_string(metadata.chartCount);
    auto paths = [&](const char* key, const auto& names) {
        json += key;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (i)
                json += ',';
            appendString(json, result.songDirectory + '/' + names[i]);
        }
        json += ']';
    };
    paths(",\"artworkPaths\":[", metadata.artworkPaths);
    paths(",\"videoPaths\":[", metadata.videoPaths);
    json += '}';
    return json.c_str();
}
