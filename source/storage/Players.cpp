#include "storage/Players.hpp"

#include <algorithm>
#include <dirent.h>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace practice {
namespace {

constexpr char lastFile[] = "/last-player";

enum class Entry { Missing, File, Directory, Invalid };

Entry entry(const std::string& path)
{
    struct stat info{};
#ifdef __3DS__
    const int result = stat(path.c_str(), &info);
#else
    const int result = lstat(path.c_str(), &info);
#endif
    if (result != 0)
        return errno == ENOENT ? Entry::Missing : Entry::Invalid;
    if (S_ISREG(info.st_mode))
        return Entry::File;
    return S_ISDIR(info.st_mode) ? Entry::Directory : Entry::Invalid;
}

bool ensureDirectory(const std::string& path)
{
    const auto type = entry(path);
    if (type != Entry::Missing)
        return type == Entry::Directory;
    const auto slash = path.rfind('/');
    if (slash != std::string::npos && slash > 0 && path[slash - 1] != ':' &&
        !ensureDirectory(path.substr(0, slash)))
        return false;
    return mkdir(path.c_str(), 0777) == 0;
}

bool validId(std::string_view id)
{
    return id.size() == 24 && id.find_first_not_of("0123456789abcdef") == id.npos;
}

bool discardFile(const std::string& path)
{
    const auto type = entry(path);
    return type == Entry::Missing || (type == Entry::File && unlink(path.c_str()) == 0);
}

bool writeText(const std::string& path, const std::string& text)
{
    if (!discardFile(path))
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
    if (entry(path) == Entry::Missing)
        path += ".backup";
    if (entry(path) != Entry::File)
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
    const auto pending = path + ".new";
    const auto backup = path + ".backup";
    std::ostringstream record;
    record.imbue(std::locale::classic());
    record << std::quoted(player.id) << ' ' << std::quoted(player.name) << '\n';
    const auto data = record.str();
    if (!writeText(pending, std::to_string(checksum(data)) + "\n" + data))
        return false;

    // FAT rename needs a vacant destination. Readers use the backup during the gap.
    const auto current = entry(path);
    if (current == Entry::File) {
        if (!discardFile(backup) || rename(path.c_str(), backup.c_str()) != 0)
            return false;
    } else if (current != Entry::Missing) {
        return false;
    }
    return rename(pending.c_str(), path.c_str()) == 0;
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
    if (!root.empty() && entry(root) == Entry::Directory)
        readSelection(root + lastFile, player);
    return player;
}

std::vector<PlayerScore> Players::leaderboard(const std::string& chart) const
{
    std::vector<PlayerScore> scores;
    const auto folders = root + "/players";
    if (chart.empty() || entry(folders) != Entry::Directory)
        return scores;
    DIR* dir = opendir(folders.c_str());
    if (!dir)
        return scores;
    while (auto item = readdir(dir)) {
        if (!validId(item->d_name))
            continue;
        const auto folder = folders + "/" + item->d_name;
        Player player;
        if (entry(folder) != Entry::Directory || !readSelection(folder + "/identity", player) ||
            player.id != item->d_name)
            continue;
        Profile saved;
        if (saved.load(folder + "/profile")) {
            const auto& best = saved.record(chart).best;
            if (best.rank != Rank::Failed)
                scores.push_back({std::move(player), best});
        }
    }
    closedir(dir);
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
    return ensureDirectory(folder) && saveSelection(folder + "/identity", player) &&
           saveSelection(root + lastFile, player);
}

}
