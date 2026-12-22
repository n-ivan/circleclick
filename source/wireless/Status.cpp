#include "wireless/Status.hpp"

namespace wireless {

void Status::reset()
{
    const std::lock_guard<std::mutex> lock(mutex);
    state = {};
    received = 0;
}

void Status::pair()
{
    const std::lock_guard<std::mutex> lock(mutex);
    state.paired = true;
}

void Status::begin(const std::string& song, std::uint64_t total)
{
    const std::lock_guard<std::mutex> lock(mutex);
    state.song = song;
    state.total = total;
    state.receiving = true;
    received = 0;
}

void Status::finish(Result result)
{
    const std::lock_guard<std::mutex> lock(mutex);
    state.receiving = false;
    state.lastSong = state.song;
    state.last = result;
    if (result == Result::Added)
        ++state.added;
}

void Status::cancel()
{
    const std::lock_guard<std::mutex> lock(mutex);
    state.receiving = false;
}

void Status::read(Snapshot& into) const
{
    const std::lock_guard<std::mutex> lock(mutex);
    into = state;
    into.received = received.load(std::memory_order_relaxed);
}

}
