#pragma once

#include "gameplay/Chart.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace practice {

enum class Rank { Failed, D, C, B, A, S, SS };
const char* rankName(Rank rank);

struct Result {
    int score = 0;
    int accuracy = 0;
    int combo = 0;
    Rank rank = Rank::Failed;
    bool noFail = false;
    unsigned mods = 0;

    static Result from(const Chart& chart);
    bool beats(const Result& previous) const;
};

struct PlayComparison {
    Result overall, sameMods;
    bool tracked = false;
    bool newOverall = false, newSameMods = false;
};

struct Record {
    Result best;
    unsigned plays = 0;
    unsigned lastPlay = 0;
    std::vector<Result> top;
    std::vector<Result> byMods;

    const Result& modBest(unsigned mods) const;
};

struct Lifetime {
    unsigned plays = 0, clears = 0;
    int combo = 0;
    std::uint64_t milliseconds = 0, objects = 0, points = 0;
    unsigned chartsCleared = 0, perfectClears = 0, moddedClears = 0;
    double accuracy() const;
};

struct Achievement {
    const char* title;
    const char* goal;
    unsigned current, target;
    bool unlocked() const { return current >= target; }
};

std::array<Achievement, 8> achievements(const Lifetime& totals);

struct Attempt {
    std::string path, label;
    unsigned play = 0, elapsed = 0;
    Result result;
};

struct Collection {
    std::string name;
    std::vector<std::string> songs;
};

class Profile {
public:
    static constexpr size_t topLimit = 10, historyLimit = 100;
    static constexpr size_t collectionLimit = 32, collectionSongLimit = 256, collectionNameLimit = 28;

    Lifetime totals;
    const Record& record(const std::string& path) const;
    PlayComparison comparison(const std::string& path, const Chart& chart) const;
    bool finish(const std::string& path, const Chart& chart, unsigned elapsed, const std::string& label = {});
    const std::deque<Attempt>& history() const { return attempts; }

    bool favourite(const std::string& audio) const;
    bool toggleFavourite(const std::string& audio);
    const std::vector<std::string>& favouriteSongs() const { return favourites; }

    const std::vector<Collection>& collections() const { return lists; }
    const Collection* collection(const std::string& name) const;
    bool contains(const std::string& name, const std::string& audio) const;
    bool createCollection(const std::string& name);
    bool renameCollection(size_t index, const std::string& name);
    void deleteCollection(size_t index);
    bool toggleCollectionSong(size_t index, const std::string& audio);

    bool load(const std::string& base);
    bool save(const std::string& base);
    enum class Reset { Failed, Saved, Complete };
    Reset resetScores(const std::string& base);

private:
    std::map<std::string, Record> records;
    std::vector<std::string> favourites;
    std::vector<Collection> lists;
    std::deque<Attempt> attempts;
    std::uint64_t generation = 0;
    bool readSlot(std::istream& input);
};

}
