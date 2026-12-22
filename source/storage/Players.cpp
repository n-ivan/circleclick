#include "storage/Players.hpp"
#include "storage/Files.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>
#include <utility>

namespace practice {
namespace {

constexpr char lastFile[] = "/last-player";

bool validId(std::string_view id)
{
    return id.size() == 24 && id.find_first_not_of("0123456789abcdef") == id.npos;
}

bool writeText(const std::string& path, const std::string& text)
{
    if (!files::discard(path))
        return false;
    auto* file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), file) == text.size() &&
                    std::fflush(file) == 0;
    return std::fclose(file) == 0 && ok;
}

std::uint32_t checksum(std::string_view data)
{
    std::uint32_t hash = 2166136261u;
    for (unsigned char byte : data)
        hash = (hash ^ byte) * 16777619u;
    return hash;
}

bool readSelection(std::string path, Player& player)
{
    if (files::kind(path) == files::Kind::Missing)
        path = files::backupPath(path);
    if (files::kind(path) != files::Kind::File)
        return false;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() > 256 || !file.seekg(0))
        return false;
    std::uint32_t expected;
    file.imbue(std::locale::classic());
    if (!(file >> expected) || file.get() != '\n')
        return false;
    std::ostringstream bytes;
    bytes << file.rdbuf();
    const auto data = bytes.str();
    if (file.bad() || checksum(data) != expected)
        return false;

    std::istringstream record(data);
    record.imbue(std::locale::classic());
    Player parsed;
    if (!(record >> std::quoted(parsed.id) >> std::quoted(parsed.name)) ||
        !validId(parsed.id) || parsed.name.empty() || parsed.name.size() > 40 ||
        record.get() != '\n' || record.peek() != std::char_traits<char>::eof())
        return false;
    player = std::move(parsed);
    return true;
}

bool saveSelection(const std::string& path, const Player& player)
{
    std::ostringstream record;
    record.imbue(std::locale::classic());
    record << std::quoted(player.id) << ' ' << std::quoted(player.name) << '\n';
    const auto data = record.str();
    if (!writeText(files::pendingPath(path), std::to_string(checksum(data)) + "\n" + data))
        return false;

    return files::replace(path);
}

}

Players::Players(std::string root) : root(std::move(root)) {}

std::string Players::directory(const Player& player) const
{
    if (root.empty() || !validId(player.id))
        return {};
    return root + "/players/" + player.id;
}

Player Players::last() const
{
    Player player;
    if (!root.empty() && files::kind(root) == files::Kind::Directory)
        readSelection(root + lastFile, player);
    return player;
}

std::vector<PlayerScore> Players::leaderboard(const std::string& chart) const
{
    std::vector<PlayerScore> scores;
    const auto folders = root + "/players";
    if (chart.empty() || files::kind(folders) != files::Kind::Directory)
        return scores;
    files::entries(folders, [&](std::string_view id) {
        if (!validId(id))
            return true;
        const auto folder = folders + "/" + std::string(id);
        Player player;
        if (files::kind(folder) != files::Kind::Directory || !readSelection(folder + "/identity", player) ||
            player.id != id)
            return true;
        Profile saved;
        if (saved.load(folder + "/profile")) {
            const auto& best = saved.record(chart).best;
            if (best.rank != Rank::Failed)
                scores.push_back({std::move(player), best});
        }
        return true;
    });
    std::sort(scores.begin(), scores.end(), [](const PlayerScore& a, const PlayerScore& b) {
        if (a.result.beats(b.result)) return true;
        if (b.result.beats(a.result)) return false;
        return a.player.id < b.player.id;
    });
    return scores;
}

bool Players::select(const Player& player)
{
    if (player.guest)
        return true;
    if (root.empty() || !validId(player.id) || player.name.empty() || player.name.size() > 40)
        return false;
    const auto folder = directory(player);
    return files::ensureDirectory(folder) && saveSelection(folder + "/identity", player) &&
           saveSelection(root + lastFile, player);
}

}
