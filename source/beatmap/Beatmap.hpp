#pragma once

#include "beatmap/HitSamples.hpp"
#include "gameplay/Coordinates.hpp"
#include "gameplay/Slider.hpp"
#include <string>
#include <vector>

namespace practice {

struct Note {
    Point point;
    int time;
    int number = 1;
    int color = 0;
    int stack = 0;
    int slider = -1;
    int spinDuration = 0;
    HitSample sample{};
};

struct Color {
    unsigned char red, green, blue;
};

struct Timing {
    double time;
    double length;
    bool uninherited = true;
};

struct BreakPeriod {
    int start, end;
};

struct Beatmap {
    std::string path, title, artist, version, audio, background;
    std::string creator, video;
    int videoStart = 0;
    int previewTime = -1;
    int countdown = 1, countdownOffset = 0;
    float difficulty = 5, size = 5, approach = -1;
    int circles = 0, sliders = 0, spinners = 0;
    std::vector<Note> notes;
    std::vector<Timing> timing;
    std::vector<BreakPeriod> breaks;
    std::vector<Slider> paths;
    double sliderMultiplier = 1.4, tickRate = 1;
    std::vector<Color> palette;
    float leniency = .7f;
    float drain = 5;
    SampleBank sampleBank = SampleBank::Normal;
    int sampleVolume = 100;
    std::vector<SamplePoint> samplePoints;
    std::vector<std::string> sampleFiles;

    SamplePoint samplePoint(double time) const;
    SoundCue sampleCue(const HitSample& sample, double time, Sound sound) const;
    HitSounds hitSounds(const HitSample& sample, double time) const;
    Color color(int index) const;
    int endTime(const Note& note) const;
    void stackCircles(int format);
    float playfieldScale(float hitRadius) const;
    void fitPlayfield();
    bool load(const std::string& filename, bool full);
};

}
