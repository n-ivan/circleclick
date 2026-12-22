#pragma once

#include "gameplay/ChartSound.hpp"
#include <3ds.h>
#include <map>
#include <vector>

namespace practice {

struct Beatmap;
struct SamplePcm;

class Audio : public ChartSound {
public:
    Audio();
    ~Audio() override;
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool available() const { return initialized; }
    void volume(int percent);
    void uiVolume(int percent);
    void hit();
    void menu(Sound sound);

    void prepare(const Beatmap& map);
    void unload();
    void clear(bool includeMenu = false);
    void play(const SoundCue& cue) override;
    void slide(const SlideSound& sound) override;
    void endSlides() override;

private:
    struct Clip {
        s16* pcm = nullptr;
        unsigned frames = 0;
        unsigned rate = 0;
        int channels = 1;
    };
    struct Voice {
        ndspWaveBuf wave{};
        const Clip* clip = nullptr;
        int volume = 0;
    };

    static constexpr int firstChannel = 3; // Music owns channel 2.
    static constexpr int loopStart = 10, loopPairs = 2;
    static constexpr int uiStart = loopStart + 2 * loopPairs;
    static constexpr int feedbackStart = uiStart + 4, failVoice = feedbackStart + 2;
    static constexpr int bankedSounds = static_cast<int>(Sound::SlideWhistle) + 1;
    static constexpr int builtinCount = bankedSounds * 2 + static_cast<int>(Sound::Count);

    bool initialized = false;
    int hitPercent = 100, uiPercent = 100;
    std::array<Clip, builtinCount> builtin{};
    std::array<Voice, failVoice + 1> voices{};
    std::array<int, loopPairs> owners{-1, -1};
    std::array<SlideSound, loopPairs> held{};
    int heldCount = 0;
    std::map<SampleKey, unsigned> custom;
    std::vector<Clip> clips;

    static unsigned builtinIndex(Sound sound, SampleBank bank);
    static Clip upload(const SamplePcm& pcm);
    const Clip& clip(const SampleKey& key) const;
    void releaseClips();
    void mix(int voice, int percent);
    void stop(int voice);
    void start(int voice, const Clip& clip, int percent, bool loop);
    void oneShot(const SoundCue& cue, int first, int end);
    void setLoop(int voice, const SoundCue* cue);
};

}
