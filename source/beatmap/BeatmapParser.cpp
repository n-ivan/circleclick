#include "beatmap/BeatmapParser.hpp"
#include "gameplay/Spinner.hpp"
#include "storage/Files.hpp"
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <strings.h>

namespace practice {

namespace {

std::string_view field(std::string_view& text, char separator = ',')
{
    auto end = text.find(separator);
    auto result = text.substr(0, end);
    text.remove_prefix(end == text.npos ? text.size() : end + 1);
    return result;
}

std::string_view skipFields(std::string_view text, int count)
{
    while (count--)
        field(text);
    return text;
}

std::string_view trim(std::string_view text)
{
    auto first = text.find_first_not_of(" \t");
    if (first == text.npos)
        return {};
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

void trimEnd(char* text)
{
    auto length = std::strlen(text);
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t'))
        text[--length] = 0;
}

int numberField(std::string_view text, int fallback = 0)
{
    text = trim(text);
    if (text.empty())
        return fallback;
    int value;
    auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() ? value : fallback;
}

SampleBank bankField(std::string_view text)
{
    int bank = numberField(text);
    return bank >= 0 && bank <= 3 ? static_cast<SampleBank>(bank) : SampleBank::Normal;
}

uint16_t sampleFile(Beatmap& map, std::string_view name)
{
    name = trim(name);
    if (name.empty() || name.size() > 255)
        return 0;
    auto existing = std::find(map.sampleFiles.begin(), map.sampleFiles.end(), name);
    if (existing != map.sampleFiles.end())
        return existing - map.sampleFiles.begin() + 1;
    if (map.sampleFiles.size() == 256)
        return 0;
    map.sampleFiles.emplace_back(name);
    return map.sampleFiles.size();
}

void readSample(Beatmap& map, HitSample& sample, std::string_view text)
{
    sample.normal = bankField(field(text, ':'));
    sample.addition = bankField(field(text, ':'));
    sample.index = std::max(0, numberField(field(text, ':')));
    sample.volume = std::clamp(numberField(field(text, ':')), 0, 100);
    sample.filename = sampleFile(map, text);
}

void readEdges(Slider& path, const HitSample& base, std::string_view flags, std::string_view banks)
{
    for (int edge = 0; edge <= path.spans && (!flags.empty() || !banks.empty()); ++edge) {
        auto mask = field(flags, '|');
        auto sets = field(banks, '|');
        HitSample sample = base;
        if (!mask.empty())
            sample.flags = numberField(mask) & 15;
        if (!sets.empty()) {
            sample.normal = bankField(field(sets, ':'));
            sample.addition = bankField(field(sets, ':'));
        }
        path.edgeSamples.push_back(sample);
    }
}

struct SliderTiming {
    double time = 0, beat = 500, speed = 1;
    bool ticks = true;
};

static std::vector<SliderTiming> sliderTimings(std::vector<Timing>& timing)
{
    std::stable_sort(timing.begin(), timing.end(), [](const Timing& left, const Timing& right) {
        return left.time < right.time;
    });
    std::vector<SliderTiming> result;
    SliderTiming state;
    for (auto point = timing.begin(); point != timing.end();) {
        const Timing* inherited = nullptr;
        bool hasBeat = false;
        state.time = point->time;
        do {
            if (!point->uninherited)
                inherited = &*point;
            else if (!hasBeat && point->length > 0) {
                state.beat = point->length;
                hasBeat = true;
            }
            ++point;
        } while (point != timing.end() && point->time == state.time);
        const double length = inherited ? inherited->length : 0;
        state.speed = length < 0 ? std::clamp(-100 / length, .1, 10.) : 1;
        state.ticks = !std::isnan(length);
        result.push_back(state);
    }
    return result;
}

static bool loadSlider(Beatmap& map, Note& note, char* line, int format,
                       const std::vector<SliderTiming>& timings)
{
    char* curve = line;
    for (int field = 0; field < 5; ++field) {
        curve = std::strchr(curve, ',');
        if (!curve)
            return false;
        ++curve;
    }
    auto end = std::strchr(curve, ',');
    int spans;
    double length;
    if (!end || std::sscanf(end, ",%d,%lf", &spans, &length) != 2)
        return false;
    auto samples = skipFields(end + 1, 2);
    auto flags = field(samples);
    auto banks = field(samples);
    readSample(map, note.sample, samples);
    *end = 0;
    auto upper = std::upper_bound(timings.begin(), timings.end(), note.time,
                                  [](int time, const SliderTiming& timing) { return time < timing.time; });
    SliderTiming timing = upper == timings.begin() ? SliderTiming{} : *std::prev(upper);
    double distance = 100 * map.sliderMultiplier;
    double spacing = timing.ticks ? distance * (format < 8 ? 1 : timing.speed) / map.tickRate : INFINITY;
    if (!(map.tickRate > 0 && std::isfinite(map.tickRate)))
        return false;
    note.slider = map.paths.size();
    auto& path = map.paths.emplace_back();
    if (!path.build(note.point, curve, spans, length, distance * timing.speed / timing.beat, spacing))
        return false;
    readEdges(path, note.sample, flags, banks);
    return true;
}

}

bool extension(const std::string& path, const char* suffix)
{
    size_t length = std::strlen(suffix);
    return path.size() >= length && !strcasecmp(path.c_str() + path.size() - length, suffix);
}

std::string relativeFile(const std::string& folder, std::string name)
{
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.empty() || name.front() == '/' || name.find(':') != std::string::npos ||
        ("/" + name + "/").find("/../") != std::string::npos)
        return {};
    return folder + "/" + name;
}

bool Beatmap::load(const std::string& filename, bool full)
{
    auto file = std::fopen(filename.c_str(), "r");
    if (!file)
        return false;
    *this = {};
    path = filename;
    auto slash = path.find_last_of('/');
    std::string folder = slash == path.npos ? "." : path.substr(0, slash);
    std::string section;
    std::vector<SliderTiming> tempos;
    bool timingDirty = true;
    int format = 0, mode = 0;
    int number = 0, comboColor = -1;
    bool afterSpinner = false;
    std::vector<char> buffer(16 * 1024);
    char* line = buffer.data();
    bool valid = true;
    while (std::fgets(line, buffer.size(), file)) {
        if (!std::strchr(line, '\n') && !std::feof(file)) {
            valid = false;
            break;
        }
        line[std::strcspn(line, "\r\n")] = 0;
        trimEnd(line);
        char* text = line + std::strspn(line, " \t");
        if (!std::strncmp(text, "\xef\xbb\xbf", 3))
            text += 3;
        if (!*text || !std::strncmp(text, "//", 2))
            continue;
        if (*text == '[') {
            section = text;
        } else if (section.empty()) {
            std::sscanf(text, "osu file format v%d", &format);
        } else if (section == "[HitObjects]") {
            int column, row, time, type;
            if (std::sscanf(text, "%d,%d,%d,%d", &column, &row, &time, &type) != 4 ||
                time < 0 || time > 86400000 || circles + sliders + spinners >= 30000) {
                valid = false;
                break;
            }
            if (!(type & 8)) {
                if (!number || (type & 4) || afterSpinner) {
                    comboColor += 1 + ((type >> 4) & 7);
                    number = 0;
                }
                ++number;
            }
            afterSpinner = type & 8;
            if (type & 3) {
                if (type & 1)
                    ++circles;
                else
                    ++sliders;
                if (full) {
                    Note note{{float(column), float(row)}, time + (format < 5 ? 24 : 0), number, comboColor};
                    auto sample = skipFields(text, 4);
                    note.sample.flags = numberField(field(sample)) & 15;
                    if (!(type & 2))
                        readSample(*this, note.sample, sample);
                    if (type & 2) {
                        if (timingDirty) {
                            tempos = sliderTimings(timing);
                            timingDirty = false;
                        }
                        if (!loadSlider(*this, note, text, format, tempos)) {
                            valid = false;
                            break;
                        }
                    }
                    notes.push_back(note);
                }
            } else if (type & 8) {
                int endTime;
                if (std::sscanf(text, "%*d,%*d,%*d,%*d,%*d,%d", &endTime) != 1 ||
                    endTime <= time || endTime > 86400000) {
                    valid = false;
                    break;
                }
                ++spinners;
                if (full) {
                    Note spinner{Spinner::center, time + (format < 5 ? 24 : 0)};
                    spinner.spinDuration = endTime - time;
                    auto sample = skipFields(text, 4);
                    spinner.sample.flags = numberField(field(sample)) & 15;
                    field(sample);
                    readSample(*this, spinner.sample, sample);
                    notes.push_back(spinner);
                }
            } else
                valid = false;
        } else if (section == "[Colours]" && full) {
            unsigned index;
            Color value;
            if (std::sscanf(text, "Combo%u : %hhu,%hhu,%hhu", &index, &value.red, &value.green, &value.blue) == 4 &&
                index >= 1 && index <= 8) {
                if (palette.size() < index)
                    palette.resize(index, {77, 246, 200});
                palette[index - 1] = value;
            }
        } else if (section == "[TimingPoints]" && full) {
            Timing point{};
            int flag = -1;
            int fields = std::sscanf(text, "%lf,%lf,%*d,%*d,%*d,%*d,%d", &point.time, &point.length, &flag);
            if (fields >= 2 && std::isfinite(point.time) && !std::isinf(point.length) && timing.size() < 8192) {
                point.uninherited = fields == 3 ? flag != 0 : point.length > 0;
                point.time += format < 5 ? 24 : 0;
                timing.push_back(point);
                timingDirty = true;
                if (std::isfinite(point.time)) {
                    auto samples = skipFields(text, 3);
                    auto bankText = trim(field(samples));
                    auto bank = bankField(bankText);
                    if (!bankText.empty() && bank == SampleBank::Auto)
                        bank = SampleBank::Normal;
                    int index = std::max(0, numberField(field(samples)));
                    int volume = numberField(field(samples), -1);
                    samplePoints.push_back({point.time, bank, index, volume});
                }
            }
        } else if (section == "[Events]") {
            BreakPeriod period{};
            if (full && (std::sscanf(text, "2 ,%d ,%d", &period.start, &period.end) == 2 ||
                         std::sscanf(text, "Break ,%d ,%d", &period.start, &period.end) == 2) &&
                period.start >= 0 && period.end > period.start && period.end <= 86400000 && breaks.size() < 8192) {
                int shift = format < 5 ? 24 : 0;
                breaks.push_back({period.start + shift, period.end + shift});
            }
            if (video.empty()) {
                std::string_view event(text);
                auto type = trim(field(event));
                if (type == "Video" || type == "1") {
                    int start = numberField(field(event), 86400001);
                    event = trim(event);
                    auto end = event.find('"', 1);
                    if (start >= -86400000 && start <= 86400000 && !event.empty() &&
                        event.front() == '"' && end != event.npos && end <= 512) {
                        video = relativeFile(folder, std::string(event.substr(1, end - 1)));
                        videoStart = start + (format < 5 ? 24 : 0);
                    }
                }
            }
            char name[512];
            if (background.empty() && (std::sscanf(text, "0, %*d, \"%511[^\"]", name) == 1 ||
                std::sscanf(text, "Background, %*d, \"%511[^\"]", name) == 1))
                background = relativeFile(folder, name);
        } else if (auto colon = std::strchr(text, ':')) {
            *colon++ = 0;
            trimEnd(text);
            colon += std::strspn(colon, " \t");
            if (!std::strcmp(text, "AudioFilename")) audio = relativeFile(folder, colon);
            else if (section == "[General]" && !std::strcmp(text, "SampleSet")) {
                auto bank = trim(colon);
                if (bank == "Soft") sampleBank = SampleBank::Soft;
                else if (bank == "Drum") sampleBank = SampleBank::Drum;
                else sampleBank = SampleBank::Normal;
            }
            else if (section == "[General]" && !std::strcmp(text, "SampleVolume"))
                sampleVolume = std::clamp(numberField(colon, 100), 0, 100);
            else if (!std::strcmp(text, "PreviewTime")) previewTime = std::atoi(colon);
            else if (!std::strcmp(text, "Countdown")) countdown = std::atoi(colon);
            else if (!std::strcmp(text, "CountdownOffset")) countdownOffset = std::atoi(colon);
            else if (!std::strcmp(text, "Mode")) mode = std::atoi(colon);
            else if (!std::strcmp(text, "Title")) title = colon;
            else if (!std::strcmp(text, "Artist")) artist = colon;
            else if (!std::strcmp(text, "Creator")) creator = colon;
            else if (!std::strcmp(text, "Version")) version = colon;
            else if (!std::strcmp(text, "OverallDifficulty")) difficulty = std::atof(colon);
            else if (!std::strcmp(text, "HPDrainRate")) drain = std::atof(colon);
            else if (!std::strcmp(text, "CircleSize")) size = std::atof(colon);
            else if (!std::strcmp(text, "ApproachRate")) approach = std::atof(colon);
            else if (!std::strcmp(text, "StackLeniency")) leniency = std::atof(colon);
            else if (!std::strcmp(text, "SliderMultiplier")) sliderMultiplier = std::atof(colon);
            else if (!std::strcmp(text, "SliderTickRate")) tickRate = std::atof(colon);
        }
    }
    valid = valid && !std::ferror(file);
    std::fclose(file);
    if (approach < 0)
        approach = difficulty;
    if (!std::isfinite(size) || !std::isfinite(approach) || !std::isfinite(difficulty) || !std::isfinite(leniency))
        return false;
    leniency = std::clamp(leniency, 0.f, 1.f);
    if (!valid || !std::isfinite(drain))
        return false;
    drain = std::clamp(drain, 0.f, 10.f);
    if (full) {
        if (timingDirty)
            sliderTimings(timing);
        std::sort(breaks.begin(), breaks.end(), [](BreakPeriod left, BreakPeriod right) { return left.start < right.start; });
        size_t merged = 0;
        for (BreakPeriod item : breaks) {
            if (merged && item.start <= breaks[merged - 1].end)
                breaks[merged - 1].end = std::max(breaks[merged - 1].end, item.end);
            else
                breaks[merged++] = item;
        }
        breaks.resize(merged);
        for (auto& point : samplePoints) {
            if (point.bank == SampleBank::Auto)
                point.bank = sampleBank;
            point.volume = point.volume < 0 ? sampleVolume : std::min(point.volume, 100);
        }
        std::stable_sort(samplePoints.begin(), samplePoints.end(), [](const SamplePoint& left, const SamplePoint& right) {
            return left.time < right.time;
        });
        std::stable_sort(notes.begin(), notes.end(), [](const Note& left, const Note& right) {
            return left.time < right.time;
        });
        stackCircles(format);
        fitPlayfield();
    }
    return format > 0 && mode == 0 && circles + sliders + spinners > 0 &&
           (extension(audio, ".mp3") || extension(audio, ".ogg"));
}

namespace {

void loadFolder(std::vector<Beatmap>& songs, const std::string& folder)
{
    if (files::kind(folder) != files::Kind::Directory)
        return;
    files::list(folder, [&](const files::Entry& entry) {
        const std::string file(entry.name);
        const auto path = folder + "/" + file;
        Beatmap map;
        if (extension(file, ".osu") && entry.kind == files::Kind::File && map.load(path, false))
            songs.push_back(std::move(map));
        return true;
    });
}

void sortSongs(std::vector<Beatmap>& songs)
{
    std::sort(songs.begin(), songs.end(), [](const Beatmap& left, const Beatmap& right) {
        if (left.title != right.title)
            return left.title < right.title;
        if (left.artist != right.artist)
            return left.artist < right.artist;
        if (left.audio != right.audio)
            return left.audio < right.audio;
        if (left.difficulty != right.difficulty)
            return left.difficulty < right.difficulty;
        return left.path < right.path;
    });
}

}

std::vector<Beatmap> scanSongs(const char* root)
{
    std::vector<Beatmap> songs;
    if (files::kind(root) != files::Kind::Directory)
        return songs;
    files::entries(root, [&](std::string_view name) {
        if (name.front() != '.')
            loadFolder(songs, std::string(root) + "/" + std::string(name));
        return true;
    });
    sortSongs(songs);
    return songs;
}

void rescanSong(std::vector<Beatmap>& songs, const std::string& root, const std::string& folder)
{
    const auto path = root + "/" + folder;
    const auto prefix = path + "/";
    songs.erase(std::remove_if(songs.begin(), songs.end(), [&](const Beatmap& map) {
        return map.path.compare(0, prefix.size(), prefix) == 0;
    }), songs.end());
    loadFolder(songs, path);
    sortSongs(songs);
}

}
