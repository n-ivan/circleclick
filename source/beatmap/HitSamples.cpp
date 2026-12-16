#include "beatmap/Beatmap.hpp"
#include <algorithm>

namespace practice {

SamplePoint Beatmap::samplePoint(double time) const
{
    auto after = std::upper_bound(samplePoints.begin(), samplePoints.end(), time,
                                  [](double t, const SamplePoint& point) { return t < point.time; });
    if (after == samplePoints.begin())
        return {time, sampleBank, 0, sampleVolume};
    return *--after;
}

SoundCue Beatmap::sampleCue(const HitSample& sample, double time, Sound sound) const
{
    auto point = samplePoint(time);
    SampleBank bank = sample.normal == SampleBank::Auto ? point.bank : sample.normal;
    if (sample.addition != SampleBank::Auto &&
        (sound == Sound::Whistle || sound == Sound::Finish || sound == Sound::Clap || sound == Sound::SlideWhistle))
        bank = sample.addition;
    return {{sound, bank, sample.index ? sample.index : point.index, sound == Sound::Hit ? sample.filename : uint16_t{0}},
            sample.volume ? sample.volume : point.volume};
}

HitSounds Beatmap::hitSounds(const HitSample& sample, double time) const
{
    HitSounds result;
    result.cues[result.count++] = sampleCue(sample, time, Sound::Hit);
    if (sample.flags & 2) result.cues[result.count++] = sampleCue(sample, time, Sound::Whistle);
    if (sample.flags & 4) result.cues[result.count++] = sampleCue(sample, time, Sound::Finish);
    if (sample.flags & 8) result.cues[result.count++] = sampleCue(sample, time, Sound::Clap);
    return result;
}

}
