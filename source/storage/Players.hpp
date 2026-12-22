#pragma once

#include "storage/Profile.hpp"
#include <string>

namespace practice {

struct Player {
    std::string id, name;
    bool guest = false;
};

struct PlayerScore {
    Player player;
    Result result;
};

class Players {
public:
    explicit Players(std::string root);
    Player last() const;
    std::vector<PlayerScore> leaderboard(const std::string& chart) const;
    bool select(const Player&);
    std::string directory(const Player&) const;

private:
    std::string root;
};

}
