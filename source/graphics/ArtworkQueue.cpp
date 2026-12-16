#include "graphics/ArtworkQueue.hpp"
#include <algorithm>

namespace practice {

void ArtworkFade::advance(int ready, bool loading)
{
    if (!loading && current != ready) {
        if (ready == previous && previous >= 0) {
            std::swap(current, previous);
            frame = duration - frame;
        } else {
            if (frame * 2 >= duration)
                previous = current;
            current = ready;
            frame = previous >= 0 && current >= 0 ? 0 : duration;
        }
    }
    if (frame < duration)
        ++frame;
    if (frame == duration)
        previous = -1;
}

bool ArtworkQueue::wanted(const std::string& path) const
{
    return std::any_of(requests.begin(), requests.begin() + count,
                       [&](const auto* item) { return *item == path; });
}

void ArtworkQueue::request(const std::string& path)
{
    if (!path.empty() && count < int(requests.size()) && !wanted(path))
        requests[count++] = &path;
}

void ArtworkQueue::select(const std::string& path)
{
    count = 0;
    request(path);
}

void ArtworkQueue::plan(const Menu& menu, const std::vector<Beatmap>& maps)
{
    count = 0;
    if (menu.groups.empty() || (menu.page != Page::Library && menu.page != Page::Home))
        return;
    int size = menu.groups.size();
    int delta = menu.song - last;
    if (last >= 0 && delta)
        direction = (delta > 0) != (std::abs(delta) > size / 2) ? 1 : -1;
    last = menu.song;
    auto add = [&](int index) {
        const auto& group = menu.groups[(index + size) % size];
        request(maps[group.first + group.difficulty].background);
    };
    add(menu.song);
    if (menu.page == Page::Home) {
        add(menu.song + 1);
        add(menu.song - 1);
        return;
    }
    for (auto card : menu.cards())
        if (card.difficulty < 0)
            add(card.group);
    for (int distance = 1; distance < std::min(size, 9); ++distance) {
        add(menu.song + direction * distance);
        if (distance % 2 == 0)
            add(menu.song - direction * distance / 2);
    }
}

int ArtworkQueue::find(const std::string& path) const
{
    if (!path.empty())
        for (int i = 0; i < capacity; ++i)
            if (paths[i] == path)
                return i;
    return -1;
}

const std::string* ArtworkQueue::next() const
{
    for (int i = 0; i < count; ++i)
        if (find(*requests[i]) < 0)
            return requests[i];
    return nullptr;
}

bool ArtworkQueue::obsolete(int pending) const
{
    if (!wanted(paths[pending]))
        return true;
    return paths[pending] != *requests[0] && find(*requests[0]) < 0;
}

int ArtworkQueue::reserve(const std::string& path)
{
    int victim = -1;
    for (int i = 0; i < capacity; ++i) {
        if (fade.holds(i))
            continue;
        if (paths[i].empty()) {
            victim = i;
            break;
        }
        if ((victim < 0 || used[i] < used[victim]) && !wanted(paths[i]))
            victim = i;
    }
    if (victim < 0)
        return -1;
    paths[victim] = path;
    touch(victim);
    return victim;
}

}
