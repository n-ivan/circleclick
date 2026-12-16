#pragma once

#include <array>
#include <cstdint>
#include <tuple>

namespace practice {

enum class SampleBank : uint8_t { Auto, Normal, Soft, Drum };
enum class Sound : uint8_t {
    Hit, Whistle, Finish, Clap, Tick, Slide, SlideWhistle,
    ComboBreak, SpinnerClear, SpinnerBonus, Fail, Move, Confirm, Back, Count
};

struct HitSample {
    SampleBank normal = SampleBank::Auto;
    SampleBank addition = SampleBank::Auto;
    uint8_t flags = 0;
    uint8_t volume = 0;
    int index = 0;
    uint16_t filename = 0;
};

struct SamplePoint {
    double time;
    SampleBank bank;
    int index;
    int volume;
};

struct SampleKey {
    Sound sound = Sound::Hit;
    SampleBank bank = SampleBank::Normal;
    int index = 0;
    uint16_t filename = 0;

    auto fields() const { return std::tie(sound, bank, index, filename); }
    bool operator<(const SampleKey& other) const { return fields() < other.fields(); }
    bool operator==(const SampleKey& other) const { return fields() == other.fields(); }
    bool custom() const { return filename || index > 0; }
};

struct SoundCue {
    SampleKey key{};
    int volume = 100;
};

struct HitSounds {
    std::array<SoundCue, 4> cues{};
    int count = 0;
    const SoundCue* begin() const { return cues.data(); }
    const SoundCue* end() const { return begin() + count; }
};

}
