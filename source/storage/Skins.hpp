#pragma once

#include "beatmap/Beatmap.hpp"
#include <array>
#include <atomic>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace practice {

// The parts of an osu! skin that CircleClick draws. Digits stay last and in order.
enum class SkinPart { Circle, Overlay, Approach, Ball, Follow, Reverse, Tick, Cursor, CursorMiddle, Trail,
                      Digit, Count = Digit + 10 };

struct SkinImage {
    std::string path;
    int density = 1; // 2 for "@2x" files, which hold twice the pixels for the same size.
};

struct SkinConfig {
    std::string name, author;
    std::string numbers = "default";
    int overlap = -2;
    bool centredCursor = true;
    std::vector<Color> combo;
    std::optional<Color> border, track, accent;

    // Unknown keys and values that make no sense are ignored, as in osu!.
    static SkinConfig parse(std::string_view text);
};

struct Skin {
    SkinConfig config;
    std::array<SkinImage, int(SkinPart::Count)> images;

    const SkinImage& image(SkinPart part, int digit = 0) const { return images[int(part) + digit]; }
    // Finds the images in one folder. False when there is nothing in it that CircleClick can use.
    bool load(const std::string& folder);
};

// Skin folders by name, ignoring case. A missing directory is an empty list.
std::vector<std::string> listSkins(const std::string& directory);

// Leaves out folders with nothing to show. Looking inside each one is slow, so call it from a worker.
std::vector<std::string> usableSkins(const std::string& directory, const std::atomic<bool>* cancel = nullptr);

// Whether an archive entry is worth extracting. Skins are mostly sounds and menu art.
bool usedBySkin(std::string_view path);

// Adjusts a colour so white text stays readable on it and it stands out from the navy menus.
Color menuAccent(Color color);

}
