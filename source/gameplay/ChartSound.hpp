#pragma once

#include "beatmap/HitSamples.hpp"

namespace practice {

struct SlideSound {
    int note;
    SoundCue normal;
    SoundCue whistle;
    bool whistling;
};

class ChartSound {
public:
    virtual ~ChartSound() = default;
    virtual void play(const SoundCue& cue) = 0;
    virtual void slide(const SlideSound& sound) = 0;
    virtual void endSlides() = 0;
};

}
