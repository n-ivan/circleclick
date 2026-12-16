#pragma once

#include "core/Menu.hpp"
#include <cstdint>

namespace practice {

struct ArtworkFade {
    static constexpr int duration = 9;
    int current = -1, previous = -1;
    int frame = duration;

    void advance(int ready, bool loading);
    bool holds(int slot) const { return current == slot || previous == slot; }
};

class ArtworkQueue {
public:
    static constexpr int capacity = 16;
    ArtworkFade fade;
    void plan(const Menu& menu, const std::vector<Beatmap>& maps);
    void select(const std::string& path);
    void request(const std::string& path);
    int find(const std::string& path) const;
    const std::string* next() const;
    bool obsolete(int pending) const;
    int reserve(const std::string& path);
    const std::string& path(int slot) const { return paths[slot]; }
    void discard(int slot) { paths[slot].clear(); }
    void touch(int slot) { used[slot] = ++clock; }

private:
    std::array<std::string, capacity> paths;
    std::array<std::uint64_t, capacity> used{};
    std::uint64_t clock = 0;
    // Requests borrow paths from the library for the current update only.
    std::array<const std::string*, 12> requests{};
    int count = 0, last = -1, direction = 1;
    bool wanted(const std::string& path) const;
};

}
