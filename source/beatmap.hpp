#pragma once

#include "practice.hpp"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <dirent.h>
#include <string>
#include <strings.h>
#include <vector>

namespace practice {

struct Note {
    Point point;
    int time;
    int number = 1;
    int color = 0;
    int stack = 0;
};

struct Color {
    unsigned char red, green, blue;
};

struct Difficulty {
    float hitRadius = radius;
    int preempt = 1000;
    int great = 50, good = 100, partial = 150;

    static Difficulty from(float size, float approach, float overall)
    {
        float circleSize = std::clamp(size, 0.f, 10.f);
        float speed = std::clamp(approach, 0.f, 10.f);
        float precision = std::clamp(overall, 0.f, 10.f);
        return {32.f * (1.f - .14f * (circleSize - 5)) * 1.00041f,
                int(speed < 5 ? 1800 - 120 * speed : 1950 - 150 * speed),
                int(80 - 6 * precision) - 1, int(140 - 8 * precision) - 1,
                int(200 - 10 * precision) - 1};
    }
};

struct Timing {
    double time;
    double length;
};

inline bool extension(const std::string& path, const char* suffix)
{
    size_t length = std::strlen(suffix);
    return path.size() >= length && !strcasecmp(path.c_str() + path.size() - length, suffix);
}

inline std::string relativeFile(const std::string& folder, std::string name)
{
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.empty() || name.front() == '/' || name.find(':') != std::string::npos ||
        ("/" + name + "/").find("/../") != std::string::npos)
        return {};
    return folder + "/" + name;
}

struct Beatmap {
    std::string path, title, artist, version, audio, background;
    float difficulty = 5, size = 5, approach = -1;
    int circles = 0, sliders = 0, spinners = 0;
    std::vector<Note> notes;
    std::vector<Timing> timing;
    std::vector<Color> palette;
    float leniency = .7f;

    Color color(int index) const
    {
        constexpr Color defaults[] = {{77, 246, 200}, {255, 167, 88}, {120, 173, 255}, {255, 125, 174}};
        return palette.empty() ? defaults[index % 4] : palette[index % palette.size()];
    }

    void stackCircles(int format)
    {
        auto rules = Difficulty::from(size, approach, difficulty);
        float threshold = rules.preempt * leniency;
        int count = notes.size();
        if (format < 6) {
            for (int index = 0; index < count; ++index) {
                Note& anchor = notes[index];
                int last = anchor.time;
                for (int later = index + 1; later < count && notes[later].time - last <= threshold; ++later) {
                    if (distanceSquared(anchor.point, notes[later].point) < 9) {
                        ++anchor.stack;
                        last = notes[later].time;
                    }
                }
            }
        } else {
            for (int index = count - 1; index > 0; --index) {
                if (notes[index].stack)
                    continue;
                int anchor = index;
                for (int earlier = index - 1; earlier >= 0; --earlier) {
                    if (notes[anchor].time - notes[earlier].time > threshold)
                        break;
                    if (distanceSquared(notes[anchor].point, notes[earlier].point) < 9) {
                        notes[earlier].stack = notes[anchor].stack + 1;
                        anchor = earlier;
                    }
                }
            }
        }
        for (Note& note : notes) {
            float shift = note.stack * rules.hitRadius * .1f;
            note.point.horizontal -= shift;
            note.point.vertical -= shift;
        }
    }

    bool load(const std::string& filename, bool full)
    {
        auto file = std::fopen(filename.c_str(), "r");
        if (!file)
            return false;
        *this = {};
        path = filename;
        std::string folder = path.substr(0, path.find_last_of('/'));
        std::string section;
        int format = 0, mode = 0;
        int number = 0, comboColor = -1;
        bool afterSpinner = false;
        char line[4096];
        bool valid = true;
        while (std::fgets(line, sizeof(line), file)) {
            if (!std::strchr(line, '\n') && !std::feof(file)) {
                valid = false;
                break;
            }
            line[std::strcspn(line, "\r\n")] = 0;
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
                if (type & 1) {
                    ++circles;
                    if (full)
                        notes.push_back({{float(column), float(row)}, time + (format < 5 ? 24 : 0), number, comboColor});
                } else if (type & 2)
                    ++sliders;
                else if (type & 8)
                    ++spinners;
                else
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
                Timing point;
                if (std::sscanf(text, "%lf,%lf", &point.time, &point.length) == 2 && timing.size() < 8192) {
                    point.time += format < 5 ? 24 : 0;
                    timing.push_back(point);
                }
            } else if (section == "[Events]") {
                char name[512];
                if (std::sscanf(text, "0,0,\"%511[^\"]", name) == 1)
                    background = relativeFile(folder, name);
            } else if (auto colon = std::strchr(text, ':')) {
                *colon++ = 0;
                colon += std::strspn(colon, " \t");
                if (!std::strcmp(text, "AudioFilename")) audio = relativeFile(folder, colon);
                else if (!std::strcmp(text, "Mode")) mode = std::atoi(colon);
                else if (!std::strcmp(text, "Title")) title = colon;
                else if (!std::strcmp(text, "Artist")) artist = colon;
                else if (!std::strcmp(text, "Version")) version = colon;
                else if (!std::strcmp(text, "OverallDifficulty")) difficulty = std::atof(colon);
                else if (!std::strcmp(text, "CircleSize")) size = std::atof(colon);
                else if (!std::strcmp(text, "ApproachRate")) approach = std::atof(colon);
                else if (!std::strcmp(text, "StackLeniency")) leniency = std::atof(colon);
            }
        }
        valid = valid && !std::ferror(file);
        std::fclose(file);
        if (approach < 0)
            approach = difficulty;
        if (!std::isfinite(size) || !std::isfinite(approach) || !std::isfinite(difficulty) || !std::isfinite(leniency))
            return false;
        leniency = std::clamp(leniency, 0.f, 1.f);
        if (full) {
            std::stable_sort(notes.begin(), notes.end(), [](const Note& left, const Note& right) {
                return left.time < right.time;
            });
            stackCircles(format);
        }
        return valid && format > 0 && mode == 0 && circles > 0 &&
               (extension(audio, ".mp3") || extension(audio, ".ogg"));
    }
};

inline std::vector<Beatmap> scanSongs(const char* root)
{
    std::vector<Beatmap> songs;
    auto parent = opendir(root);
    if (!parent)
        return songs;
    while (auto entry = readdir(parent)) {
        if (entry->d_name[0] == '.')
            continue;
        std::string folder = std::string(root) + "/" + entry->d_name;
        auto directory = opendir(folder.c_str());
        if (!directory)
            continue;
        while (auto item = readdir(directory)) {
            Beatmap map;
            if (extension(item->d_name, ".osu") && map.load(folder + "/" + item->d_name, false))
                songs.push_back(std::move(map));
        }
        closedir(directory);
    }
    closedir(parent);
    std::sort(songs.begin(), songs.end(), [](const Beatmap& left, const Beatmap& right) {
        if (left.title != right.title)
            return left.title < right.title;
        return left.difficulty < right.difficulty;
    });
    return songs;
}

}
