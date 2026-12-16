#include "core/Profile.hpp"
#include <sys/stat.h>
#include <cerrno>
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace practice {

namespace {
Rank grade(const Chart& chart)
{
    if (chart.failed || !chart.next)
        return Rank::Failed;
    int perfect = chart.perfect * 100;
    int total = chart.next;
    if (chart.perfect == total) return Rank::SS;
    if (!chart.misses() && perfect > 90 * total && chart.partial * 100 < total) return Rank::S;
    if ((!chart.misses() && perfect > 80 * total) || perfect > 90 * total) return Rank::A;
    if ((!chart.misses() && perfect > 70 * total) || perfect > 80 * total) return Rank::B;
    return perfect > 60 * total ? Rank::C : Rank::D;
}

constexpr size_t maxBytes = 8 * 1024 * 1024;

std::uint32_t checksum(const std::string& text)
{
    std::uint32_t hash = 2166136261u;
    for (unsigned char value : text)
        hash = (hash ^ value) * 16777619u;
    return hash;
}
}

const char* rankName(Rank rank)
{
    static constexpr const char* names[] = {"F", "D", "C", "B", "A", "S", "SS"};
    return names[static_cast<int>(rank)];
}

Result Result::from(const Chart& chart)
{
    return {chart.score(), int(chart.accuracy() * 100 + .5), chart.best, grade(chart), chart.noFail};
}

bool Result::beats(const Result& previous) const
{
    if (rank == Rank::Failed)
        return false;
    return previous.rank == Rank::Failed || score > previous.score ||
           (score == previous.score && accuracy > previous.accuracy);
}

double Lifetime::accuracy() const
{
    return objects ? points / (3.0 * objects) : 0;
}

const Record& Profile::record(const std::string& path) const
{
    static const Record empty;
    auto found = records.find(path);
    return found == records.end() ? empty : found->second;
}

bool Profile::finish(const std::string& path, const Chart& chart, unsigned elapsed)
{
    if (!chart.finished() || !chart.next)
        return false;
    auto& entry = records[path];
    ++entry.plays;
    entry.lastPlay = ++totals.plays;
    totals.clears += !chart.failed;
    totals.combo = std::max(totals.combo, chart.best);
    totals.milliseconds += elapsed;
    totals.objects += chart.next;
    totals.points += chart.score() - chart.bonus;
    Result result = Result::from(chart);
    if (!result.beats(entry.best))
        return false;
    entry.best = result;
    return true;
}

bool Profile::favourite(const std::string& audio) const
{
    return favourites.count(audio) != 0;
}

void Profile::toggleFavourite(const std::string& audio)
{
    if (!favourites.erase(audio))
        favourites.insert(audio);
}

bool Profile::save(const std::string& base)
{
    std::ostringstream data;
    data << "CC1 " << generation + 1 << ' ' << totals.plays << ' ' << totals.clears << ' '
         << totals.combo << ' ' << totals.milliseconds << ' ' << totals.objects << ' ' << totals.points
         << ' ' << records.size() << ' ' << favourites.size() << '\n';
    for (const auto& [path, entry] : records) {
        const auto& best = entry.best;
        data << std::quoted(path) << ' ' << entry.plays << ' ' << entry.lastPlay << ' '
             << best.score << ' ' << best.accuracy << ' ' << best.combo << ' '
             << int(best.rank) << ' ' << best.noFail << '\n';
    }
    for (const auto& audio : favourites)
        data << std::quoted(audio) << '\n';
    auto body = data.str();
    if (!data || body.size() > maxBytes)
        return false;
    // Alternate slots so an interrupted write leaves the last good generation intact.
    auto path = base + (generation % 2 ? ".b" : ".a");
    auto file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    auto hash = checksum(body);
    bool ok = std::fwrite(&hash, sizeof(hash), 1, file) == 1 &&
              std::fwrite(body.data(), 1, body.size(), file) == body.size();
    if (std::fclose(file) || !ok)
        return false;
    ++generation;
    return true;
}

Profile::Reset Profile::resetScores(const std::string& base)
{
    for (const auto* extension : {".a", ".b"}) {
        struct stat info{};
        auto path = base + extension;
#ifdef __3DS__
        int result = stat(path.c_str(), &info);
#else
        int result = lstat(path.c_str(), &info);
#endif
        if (result ? errno != ENOENT : !S_ISREG(info.st_mode))
            return Reset::Failed;
    }
    Profile cleared;
    cleared.favourites = favourites;
    cleared.generation = generation;
    if (!cleared.save(base))
        return Reset::Failed;
    *this = std::move(cleared);
    // A later fallback to the other slot must not restore the scores.
    return save(base) ? Reset::Complete : Reset::Saved;
}

bool Profile::readSlot(const std::string& path)
{
    auto file = std::fopen(path.c_str(), "rb");
    if (!file)
        return errno == ENOENT;
    std::uint32_t hash;
    std::string body;
    bool ok = std::fread(&hash, sizeof(hash), 1, file) == 1;
    char block[1024];
    while (auto count = std::fread(block, 1, sizeof(block), file)) {
        body.append(block, count);
        if (body.size() > maxBytes)
            break;
    }
    ok = ok && !std::ferror(file) && body.size() <= maxBytes && checksum(body) == hash;
    std::fclose(file);
    if (!ok)
        return false;
    std::istringstream input(body);
    std::string version;
    size_t entries, stars;
    if (!(input >> version >> generation >> totals.plays >> totals.clears >> totals.combo
                >> totals.milliseconds >> totals.objects >> totals.points >> entries >> stars) ||
        version != "CC1" || !generation || totals.clears > totals.plays || entries > totals.plays)
        return false;
    std::string key;
    for (size_t index = 0; index < entries; ++index) {
        Record entry;
        int rank;
        auto& best = entry.best;
        if (!(input >> std::quoted(key) >> entry.plays >> entry.lastPlay >> best.score >> best.accuracy
                    >> best.combo >> rank >> best.noFail) || key.empty() || rank < 0 || rank > int(Rank::SS)
            || best.accuracy < 0 || best.accuracy > 10000 || entry.lastPlay > totals.plays)
            return false;
        best.rank = static_cast<Rank>(rank);
        if (!records.emplace(key, entry).second)
            return false;
    }
    for (size_t index = 0; index < stars; ++index)
        if (!(input >> std::quoted(key)) || key.empty() || !favourites.insert(key).second)
            return false;
    return (input >> std::ws).eof();
}

bool Profile::load(const std::string& base)
{
    Profile first, second;
    bool firstOk = first.readSlot(base + ".a");
    bool secondOk = second.readSlot(base + ".b");
    if (firstOk && first.generation && (!secondOk || first.generation >= second.generation))
        *this = std::move(first);
    else if (secondOk && second.generation)
        *this = std::move(second);
    else if (firstOk && secondOk)
        *this = {};
    else
        return false;
    return true;
}

}
