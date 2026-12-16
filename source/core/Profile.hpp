#pragma once

#include "gameplay/Chart.hpp"
#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace practice {

enum class Rank { Failed, D, C, B, A, S, SS };
const char* rankName(Rank rank);

struct Result {
    int score = 0;
    int accuracy = 0;
    int combo = 0;
    Rank rank = Rank::Failed;
    bool noFail = false;

    static Result from(const Chart& chart);
    bool beats(const Result& previous) const;
};

struct Record {
    Result best;
    unsigned plays = 0;
    unsigned lastPlay = 0;
};

struct Lifetime {
    unsigned plays = 0, clears = 0;
    int combo = 0;
    std::uint64_t milliseconds = 0, objects = 0, points = 0;
    double accuracy() const;
};

class Profile {
public:
    Lifetime totals;
    const Record& record(const std::string& path) const;
    bool finish(const std::string& path, const Chart& chart, unsigned elapsed);
    bool favourite(const std::string& audio) const;
    void toggleFavourite(const std::string& audio);
    bool load(const std::string& base);
    bool save(const std::string& base);
    enum class Reset { Failed, Saved, Complete };
    Reset resetScores(const std::string& base);

private:
    std::map<std::string, Record> records;
    std::set<std::string> favourites;
    std::uint64_t generation = 0;
    bool readSlot(const std::string& path);
};

}
