#pragma once

#include <string>

namespace practice {

enum Mod : unsigned {
  NoFail = 1,
  Easy = 2,
  HardRock = 4,
  Hidden = 8,
  DoubleTime = 16,
  HalfTime = 32,
  Flashlight = 64,
  Autoplay = 128,
};

inline unsigned toggleMod(unsigned mods, Mod mod) {
  if (mods & mod) {
    return mods & ~mod;
  }

  switch (mod) {
  case Mod::Easy: mods &= ~Mod::HardRock; break;
  case Mod::HardRock: mods &= ~Mod::Easy; break;
  case Mod::DoubleTime: mods &= ~Mod::HalfTime; break;
  case Mod::HalfTime: mods &= ~Mod::DoubleTime; break;
  default: break;
  }
  return mods | mod;
}

inline bool validMods(unsigned mods) {
  constexpr unsigned known = Mod::NoFail | Mod::Easy | Mod::HardRock | Mod::Hidden |
                             Mod::DoubleTime | Mod::HalfTime | Mod::Flashlight | Mod::Autoplay;
  constexpr unsigned difficulty = Mod::Easy | Mod::HardRock;
  constexpr unsigned speed = Mod::DoubleTime | Mod::HalfTime;
  return !(mods & ~known) && (mods & difficulty) != difficulty && (mods & speed) != speed;
}

inline double modMultiplier(unsigned mods) {
  if (mods & Mod::Autoplay) {
    return 0.0;
  }
  double multiplier = 1.0;
  if (mods & Mod::NoFail) multiplier *= 0.50;
  if (mods & Mod::Easy) multiplier *= 0.50;
  if (mods & Mod::HardRock) multiplier *= 1.06;
  if (mods & Mod::Hidden) multiplier *= 1.06;
  if (mods & Mod::DoubleTime) multiplier *= 1.12;
  if (mods & Mod::HalfTime) multiplier *= 0.30;
  if (mods & Mod::Flashlight) multiplier *= 1.12;
  return multiplier;
}

inline double modRate(unsigned mods) {
  if (mods & Mod::DoubleTime) return 1.5;
  if (mods & Mod::HalfTime) return 0.75;
  return 1.0;
}

inline std::string modLabel(unsigned mods) {
  constexpr struct {
    Mod flag;
    const char *label;
  } entries[] = {
      {Mod::NoFail, "NF"}, {Mod::Easy, "EZ"}, {Mod::HardRock, "HR"},
      {Mod::Hidden, "HD"}, {Mod::DoubleTime, "DT"}, {Mod::HalfTime, "HT"},
      {Mod::Flashlight, "FL"}, {Mod::Autoplay, "AT"},
  };

  std::string label;
  for (const auto &entry : entries) {
    if (!(mods & entry.flag)) continue;
    if (!label.empty()) label += '+';
    label += entry.label;
  }
  return label;
}

} // namespace practice
