#include "storage/Profile.hpp"
#include "gameplay/Mods.hpp"
#include "storage/ImportText.hpp"
#include <sys/stat.h>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <streambuf>
#include <string_view>
#include <utility>

namespace practice {

namespace {
Rank grade(const Chart& chart)
{
    if (chart.failed || !chart.next)
        return Rank::Failed;
    auto perfect = std::int64_t(chart.perfect) * 100;
    auto total = std::int64_t(chart.next);
    if (chart.perfect == total) return Rank::SS;
    if (!chart.misses() && perfect > 90 * total && std::int64_t(chart.partial) * 100 < total) return Rank::S;
    if ((!chart.misses() && perfect > 80 * total) || perfect > 90 * total) return Rank::A;
    if ((!chart.misses() && perfect > 70 * total) || perfect > 80 * total) return Rank::B;
    return perfect > 60 * total ? Rank::C : Rank::D;
}

constexpr size_t maxBytes = 8 * 1024 * 1024;
constexpr size_t maxPath = 4096, maxLabel = 192, maxRecords = 32768, maxFavourites = 16384;
constexpr size_t maxModSets = Mod::Autoplay, maxNameBytes = Profile::collectionNameLimit * 4;
constexpr auto maxGeneration = std::numeric_limits<std::uint64_t>::max() - 2;
constexpr std::uint32_t hashStart = 2166136261u;

std::uint32_t checksum(std::uint32_t hash, const char* bytes, size_t size)
{
    for (size_t index = 0; index < size; ++index)
        hash = (hash ^ static_cast<unsigned char>(bytes[index])) * 16777619u;
    return hash;
}

class SlotBuffer : public std::streambuf {
public:
    explicit SlotBuffer(std::FILE* file) : file(file) { setp(buffer, buffer + sizeof(buffer)); }
    std::uint32_t hash = hashStart;

private:
    std::FILE* file;
    char buffer[4096];
    size_t size = 0;

    int sync() override
    {
        auto count = size_t(pptr() - pbase());
        if (count > maxBytes - size || std::fwrite(buffer, 1, count, file) != count)
            return -1;
        hash = checksum(hash, buffer, count);
        size += count;
        setp(buffer, buffer + sizeof(buffer));
        return 0;
    }

    int_type overflow(int_type value) override
    {
        if (sync() != 0)
            return traits_type::eof();
        if (!traits_type::eq_int_type(value, traits_type::eof())) {
            *pptr() = traits_type::to_char_type(value);
            pbump(1);
        }
        return traits_type::not_eof(value);
    }
};

enum class Slot { Missing, Regular, Invalid };

Slot slotStatus(const std::string& path)
{
    struct stat info{};
#ifdef __3DS__
    int result = stat(path.c_str(), &info);
#else
    int result = lstat(path.c_str(), &info);
#endif
    if (result)
        return errno == ENOENT ? Slot::Missing : Slot::Invalid;
    return S_ISREG(info.st_mode) ? Slot::Regular : Slot::Invalid;
}

std::uint64_t inspectSlot(std::ifstream& input, const std::string& path)
{
    input.open(path, std::ios::binary);
    std::uint32_t expected;
    if (!input.read(reinterpret_cast<char*>(&expected), sizeof(expected)))
        return 0;
    std::uint32_t hash = hashStart;
    size_t size = 0;
    char block[4096];
    while (input.read(block, sizeof(block)) || input.gcount()) {
        size += input.gcount();
        if (size > maxBytes)
            return 0;
        hash = checksum(hash, block, input.gcount());
    }
    if (!input.eof() || input.bad() || hash != expected)
        return 0;
    input.clear();
    input.seekg(sizeof(expected));
    char version[4]{};
    std::uint64_t generation;
    if (!input.read(version, sizeof(version)) || (std::string_view(version, 4) != "CC1 " &&
        std::string_view(version, 4) != "CC2 ") || !(input >> generation) || generation > maxGeneration)
        return 0;
    return generation;
}

bool validPath(const std::string& value)
{
    return !value.empty() && value.size() <= maxPath && value.find('\0') == std::string::npos;
}

bool readQuoted(std::istream& input, std::string& value, size_t limit)
{
    value.clear();
    if ((input >> std::ws).get() != '"')
        return false;
    for (;;) {
        int character = input.get();
        if (character == '"')
            return true;
        if (character == '\\')
            character = input.get();
        if (character <= 0 || value.size() == limit)
            return false;
        value.push_back(char(character));
    }
}

template <typename Number>
bool readUnsigned(std::istream& input, Number& value)
{
    return (input >> std::ws).peek() != '-' && bool(input >> value);
}

void writeResult(std::ostream& out, const Result& result)
{
    out << result.score << ' ' << result.accuracy << ' ' << result.combo << ' ' << int(result.rank)
        << ' ' << result.mods << '\n';
}

bool readResult(std::istream& input, Result& result, bool legacy)
{
    int rank;
    unsigned mods;
    if (!(input >> result.score >> result.accuracy >> result.combo >> rank) || !readUnsigned(input, mods) ||
        result.score < 0 || result.accuracy < 0 || result.accuracy > 10000 || result.combo < 0 ||
        rank < int(Rank::Failed) || rank > int(Rank::SS))
        return false;
    if (legacy) {
        if (mods > 1)
            return false;
        mods = mods ? unsigned(Mod::NoFail) : 0u;
        result.score = int(std::lround(result.score * modMultiplier(mods)));
    }
    if (mods >= maxModSets || !validMods(mods))
        return false;
    result.rank = static_cast<Rank>(rank);
    result.mods = mods;
    result.noFail = mods & Mod::NoFail;
    return true;
}

std::string nameKey(const std::string& name)
{
    std::string lower = name;
    for (auto& character : lower)
        if (character >= 'A' && character <= 'Z')
            character += 'a' - 'A';
    return lower;
}

std::string cleanName(const std::string& name)
{
    auto first = name.find_first_not_of(' ');
    if (first == std::string::npos)
        return {};
    auto size = name.find_last_not_of(' ') - first + 1;
    if (size > maxNameBytes)
        return {};
    auto clean = name.substr(first, size);
    auto remaining = std::string_view(clean);
    for (size_t characters = 0; !remaining.empty(); ++characters) {
        auto width = Import::detail::utf8Width(remaining);
        auto first = static_cast<unsigned char>(remaining.front());
        if (!width || first < 32 || first == 127 || characters == Profile::collectionNameLimit)
            return {};
        remaining.remove_prefix(width);
    }
    const auto key = nameKey(clean);
    return key == "favourites" || key == "all songs" ? std::string{} : clean;
}

bool toggleSong(std::vector<std::string>& songs, const std::string& audio, size_t limit)
{
    auto at = std::lower_bound(songs.begin(), songs.end(), audio);
    if (at != songs.end() && *at == audio)
        songs.erase(at);
    else if (songs.size() < limit && validPath(audio))
        songs.insert(at, audio);
    else
        return false;
    return true;
}

bool readSongs(std::istream& input, std::vector<std::string>& songs, size_t size)
{
    std::string path;
    for (size_t index = 0; index < size; ++index) {
        if (!readQuoted(input, path, maxPath) || path.empty() || (!songs.empty() && songs.back() >= path))
            return false;
        songs.push_back(path);
    }
    return true;
}

bool eligible(const Chart& chart, const Result& result)
{
    return chart.finished() && chart.next > 0 && !(result.mods & Mod::Autoplay) && validMods(result.mods);
}

void insertTop(std::vector<Result>& scores, const Result& result)
{
    auto position = std::find_if(scores.begin(), scores.end(), [&](const Result& score) { return result.beats(score); });
    if (scores.size() < Profile::topLimit || position != scores.end()) {
        if (scores.size() == Profile::topLimit) {
            auto index = position - scores.begin();
            scores.pop_back();
            position = scores.begin() + index;
        }
        scores.insert(position, result);
    }
}
}

const char* rankName(Rank rank)
{
    static constexpr const char* names[] = {"F", "D", "C", "B", "A", "S", "SS"};
    return names[static_cast<int>(rank)];
}

Result Result::from(const Chart& chart)
{
    unsigned mods = chart.activeMods ? chart.activeMods : chart.noFail ? unsigned(Mod::NoFail) : 0u;
    return {chart.score(), int(chart.accuracy() * 100 + .5), chart.best, grade(chart), bool(mods & Mod::NoFail), mods};
}

bool Result::beats(const Result& previous) const
{
    if (rank == Rank::Failed)
        return false;
    return previous.rank == Rank::Failed || score > previous.score ||
           (score == previous.score && accuracy > previous.accuracy);
}

const Result& Record::modBest(unsigned mods) const
{
    static const Result empty;
    auto at = std::find_if(byMods.begin(), byMods.end(), [mods](const Result& score) { return score.mods == mods; });
    return at == byMods.end() ? empty : *at;
}

double Lifetime::accuracy() const
{
    return objects ? points / (3.0 * objects) : 0;
}

std::array<Achievement, 8> achievements(const Lifetime& totals)
{
    return {{{"First Clear", "Clear a chart", totals.clears, 1},
             {"Getting Started", "Finish 10 attempts", totals.plays, 10},
             {"Set List", "Clear 5 different charts", totals.chartsCleared, 5},
             {"On a Roll", "Reach a 100x combo", unsigned(totals.combo), 100},
             {"Perfect Run", "Earn an SS rank", totals.perfectClears, 1},
             {"Switch It Up", "Clear 10 times with mods", totals.moddedClears, 10},
             {"Marathon", "Play for 60 minutes", unsigned(std::min<std::uint64_t>(60, totals.milliseconds / 60000)), 60},
             {"Regular", "Record 100 clears", totals.clears, 100}}};
}

const Record& Profile::record(const std::string& path) const
{
    static const Record empty;
    auto found = records.find(path);
    return found == records.end() ? empty : found->second;
}

PlayComparison Profile::comparison(const std::string& path, const Chart& chart) const
{
    const auto result = Result::from(chart);
    PlayComparison comparison;
    comparison.tracked = eligible(chart, result) && validPath(path) && totals.plays != std::numeric_limits<unsigned>::max();
    if (comparison.tracked) {
        const auto& entry = record(path);
        comparison.overall = entry.best;
        comparison.sameMods = entry.modBest(result.mods);
        if (entry.plays || records.size() < maxRecords) {
            comparison.newOverall = result.beats(comparison.overall);
            comparison.newSameMods = result.beats(comparison.sameMods);
        }
    }
    return comparison;
}

bool Profile::finish(const std::string& path, const Chart& chart, unsigned elapsed, const std::string& label)
{
    const auto result = Result::from(chart);
    const auto previous = comparison(path, chart);
    if (!previous.tracked)
        return false;
    ++totals.plays;
    totals.clears += result.rank != Rank::Failed;
    totals.combo = std::max(totals.combo, chart.best);
    totals.milliseconds += elapsed;
    totals.objects += chart.next;
    std::uint64_t points = 300ull * chart.perfect + 100ull * chart.good + 50ull * chart.partial;
    totals.points += std::min(points, std::numeric_limits<std::uint64_t>::max() - totals.points);
    totals.perfectClears += result.rank == Rank::SS;
    totals.moddedClears += result.rank != Rank::Failed && result.mods;
    size_t labelSize = 0;
    auto text = std::string_view(label);
    while (labelSize < text.size()) {
        auto width = Import::detail::utf8Width(text.substr(labelSize));
        if (!width || width > maxLabel - labelSize || static_cast<unsigned char>(text[labelSize]) < 32)
            break;
        labelSize += width;
    }
    attempts.push_front({path, label.substr(0, labelSize), totals.plays, elapsed, result});
    if (attempts.size() > historyLimit)
        attempts.pop_back();
    auto existing = records.find(path);
    if (existing == records.end() && records.size() == maxRecords)
        return false;
    auto& entry = existing == records.end() ? records.try_emplace(path).first->second : existing->second;
    ++entry.plays;
    entry.lastPlay = totals.plays;
    if (result.rank != Rank::Failed) {
        totals.chartsCleared += entry.best.rank == Rank::Failed;
        insertTop(entry.top, result);
        entry.best = entry.top.front();
        if (previous.newSameMods) {
            auto at = std::find_if(entry.byMods.begin(), entry.byMods.end(),
                                   [&](const Result& score) { return score.mods == result.mods; });
            if (at != entry.byMods.end())
                entry.byMods.erase(at);
            auto position = std::find_if(entry.byMods.begin(), entry.byMods.end(),
                                         [&](const Result& score) { return result.beats(score); });
            entry.byMods.insert(position, result);
        }
    }
    return previous.newOverall;
}

bool Profile::favourite(const std::string& audio) const
{
    return std::binary_search(favourites.begin(), favourites.end(), audio);
}

bool Profile::toggleFavourite(const std::string& audio)
{
    return toggleSong(favourites, audio, maxFavourites);
}

const Collection* Profile::collection(const std::string& name) const
{
    auto at = std::find_if(lists.begin(), lists.end(), [&](const Collection& list) { return list.name == name; });
    return at == lists.end() ? nullptr : &*at;
}

bool Profile::contains(const std::string& name, const std::string& audio) const
{
    auto list = collection(name);
    return list && std::binary_search(list->songs.begin(), list->songs.end(), audio);
}

bool Profile::createCollection(const std::string& name)
{
    if (lists.size() >= collectionLimit)
        return false;
    lists.emplace_back();
    if (renameCollection(lists.size() - 1, name))
        return true;
    lists.pop_back();
    return false;
}

bool Profile::renameCollection(size_t index, const std::string& name)
{
    auto clean = cleanName(name);
    if (index >= lists.size() || clean.empty())
        return false;
    auto key = nameKey(clean);
    for (size_t other = 0; other < lists.size(); ++other)
        if (other != index && nameKey(lists[other].name) == key)
            return false;
    lists[index].name = std::move(clean);
    return true;
}

void Profile::deleteCollection(size_t index)
{
    if (index < lists.size())
        lists.erase(lists.begin() + index);
}

bool Profile::toggleCollectionSong(size_t index, const std::string& audio)
{
    return index < lists.size() && toggleSong(lists[index].songs, audio, collectionSongLimit);
}

bool Profile::save(const std::string& base)
{
    auto path = base + (generation % 2 ? ".b" : ".a");
    if (generation >= maxGeneration || slotStatus(path) == Slot::Invalid)
        return false;
    auto file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    SlotBuffer buffer(file);
    std::ostream data(&buffer);
    std::uint32_t placeholder = 0;
    bool ok = std::fwrite(&placeholder, sizeof(placeholder), 1, file) == 1;
    if (ok) {
        data << "CC2 " << generation + 1 << ' ' << totals.plays << ' ' << totals.clears << ' '
             << totals.combo << ' ' << totals.milliseconds << ' ' << totals.objects << ' ' << totals.points << ' '
             << totals.chartsCleared << ' ' << totals.perfectClears << ' ' << totals.moddedClears << ' '
             << records.size() << ' ' << favourites.size() << ' ' << lists.size() << ' ' << attempts.size() << '\n';
        for (const auto& [key, entry] : records) {
            if (!data)
                break;
            data << std::quoted(key) << ' ' << entry.plays << ' ' << entry.lastPlay << ' '
                 << entry.top.size() << ' ' << entry.byMods.size() << '\n';
            for (const auto& result : entry.top)
                writeResult(data, result);
            for (const auto& result : entry.byMods)
                writeResult(data, result);
        }
        for (const auto& audio : favourites)
            data << std::quoted(audio) << '\n';
        for (const auto& list : lists) {
            data << std::quoted(list.name) << ' ' << list.songs.size() << '\n';
            for (const auto& audio : list.songs)
                data << std::quoted(audio) << '\n';
        }
        for (const auto& attempt : attempts) {
            data << std::quoted(attempt.path) << ' ' << std::quoted(attempt.label) << ' '
                 << attempt.play << ' ' << attempt.elapsed << ' ';
            writeResult(data, attempt.result);
        }
        ok = bool(data.flush()) && std::fseek(file, 0, SEEK_SET) == 0 &&
             std::fwrite(&buffer.hash, sizeof(buffer.hash), 1, file) == 1;
    }
    if (std::fclose(file) != 0 || !ok)
        return false;
    ++generation;
    return true;
}

Profile::Reset Profile::resetScores(const std::string& base)
{
    if (slotStatus(base + ".a") == Slot::Invalid || slotStatus(base + ".b") == Slot::Invalid)
        return Reset::Failed;
    Profile cleared;
    cleared.favourites = favourites;
    cleared.lists = lists;
    cleared.generation = generation;
    if (!cleared.save(base))
        return Reset::Failed;
    *this = std::move(cleared);
    // A later fallback to the other slot must not restore the scores.
    return save(base) ? Reset::Complete : Reset::Saved;
}

bool Profile::readSlot(std::istream& input)
{
    input.seekg(sizeof(std::uint32_t));
    std::string version;
    size_t entries, stars, collections = 0, history = 0;
    if (!(input >> version) || !readUnsigned(input, generation) || !generation ||
        !readUnsigned(input, totals.plays) || !readUnsigned(input, totals.clears) || !(input >> totals.combo) ||
        !readUnsigned(input, totals.milliseconds) || !readUnsigned(input, totals.objects) ||
        !readUnsigned(input, totals.points) || totals.clears > totals.plays || totals.combo < 0 ||
        totals.milliseconds > std::uint64_t(totals.plays) * std::numeric_limits<unsigned>::max() ||
        totals.objects > std::uint64_t(totals.plays) * std::numeric_limits<int>::max() ||
        (totals.objects <= std::numeric_limits<std::uint64_t>::max() / 300 && totals.points > totals.objects * 300))
        return false;
    bool legacy = version == "CC1";
    if (!legacy && (version != "CC2" || !readUnsigned(input, totals.chartsCleared) ||
        !readUnsigned(input, totals.perfectClears) || !readUnsigned(input, totals.moddedClears) ||
        totals.chartsCleared > totals.clears || totals.perfectClears > totals.clears || totals.moddedClears > totals.clears))
        return false;
    if (!readUnsigned(input, entries) || !readUnsigned(input, stars) || entries > totals.plays ||
        entries > maxRecords || stars > maxFavourites)
        return false;
    if (!legacy && (!readUnsigned(input, collections) || !readUnsigned(input, history) ||
        collections > collectionLimit || history > historyLimit || history > totals.plays))
        return false;

    std::string key;
    unsigned chartsCleared = 0;
    for (size_t index = 0; index < entries; ++index) {
        Record entry;
        if (!readQuoted(input, key, maxPath) || key.empty() || !readUnsigned(input, entry.plays) ||
            !readUnsigned(input, entry.lastPlay) || !entry.plays || entry.plays > entry.lastPlay || entry.lastPlay > totals.plays)
            return false;
        if (legacy) {
            if (!readResult(input, entry.best, true))
                return false;
            if (entry.best.rank != Rank::Failed) {
                entry.top.push_back(entry.best);
                entry.byMods.push_back(entry.best);
                totals.perfectClears += entry.best.rank == Rank::SS;
                totals.moddedClears += entry.best.mods != 0;
            }
        } else {
            size_t top, mods;
            if (!readUnsigned(input, top) || !readUnsigned(input, mods) || top > topLimit || mods > maxModSets ||
                top > entry.plays || mods > entry.plays || bool(top) != bool(mods))
                return false;
            std::array<bool, maxModSets> seen{};
            for (auto* scores : {&entry.top, &entry.byMods}) {
                size_t count = scores == &entry.top ? top : mods;
                for (size_t row = 0; row < count; ++row) {
                    Result result;
                    if (!readResult(input, result, false) || result.rank == Rank::Failed ||
                        (!scores->empty() && result.beats(scores->back())))
                        return false;
                    if (scores == &entry.byMods && std::exchange(seen[result.mods], true))
                        return false;
                    scores->push_back(result);
                }
            }
            if (top) {
                entry.best = entry.top.front();
                if (entry.byMods.front().beats(entry.best))
                    return false;
                for (const auto& result : entry.top) {
                    const auto& mod = entry.modBest(result.mods);
                    if (mod.rank == Rank::Failed || result.beats(mod))
                        return false;
                }
            }
        }
        chartsCleared += entry.best.rank != Rank::Failed;
        if (!records.emplace(key, std::move(entry)).second)
            return false;
    }
    if (legacy)
        totals.chartsCleared = chartsCleared;
    if (totals.chartsCleared != chartsCleared || chartsCleared > totals.clears || !readSongs(input, favourites, stars))
        return false;
    for (size_t index = 0; index < collections; ++index) {
        size_t members;
        if (!readQuoted(input, key, maxNameBytes) || cleanName(key) != key || !createCollection(key) ||
            !readUnsigned(input, members) || members > collectionSongLimit || !readSongs(input, lists.back().songs, members))
            return false;
    }
    for (size_t index = 0; index < history; ++index) {
        Attempt attempt;
        if (!readQuoted(input, attempt.path, maxPath) || attempt.path.empty() || !readQuoted(input, attempt.label, maxLabel) ||
            !readUnsigned(input, attempt.play) || !attempt.play || attempt.play > totals.plays ||
            (!attempts.empty() && attempt.play >= attempts.back().play) || !readUnsigned(input, attempt.elapsed) ||
            !readResult(input, attempt.result, false))
            return false;
        attempts.push_back(std::move(attempt));
    }
    return (input >> std::ws).eof() && !input.bad();
}

bool Profile::load(const std::string& base)
{
    std::ifstream slots[2];
    std::uint64_t generations[2]{};
    bool empty = true;
    for (int index = 0; index < 2; ++index) {
        auto path = base + (index ? ".b" : ".a");
        auto status = slotStatus(path);
        empty = empty && status == Slot::Missing;
        if (status == Slot::Regular)
            generations[index] = inspectSlot(slots[index], path);
    }
    if (empty) {
        *this = {};
        return true;
    }
    int newest = generations[1] > generations[0] ? 1 : 0;
    for (int index : {newest, 1 - newest}) {
        Profile candidate;
        if (generations[index] && candidate.readSlot(slots[index])) {
            *this = std::move(candidate);
            return true;
        }
    }
    return false;
}

}
