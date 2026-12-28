#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace wireless {

// What the server is doing, for the console screen. The server writes it and the UI takes
// a copy once per frame. The lock is never held during network or SD work.
class Status {
public:
    enum class Result { None, Added, Duplicate, Failed };

    struct Snapshot {
        bool paired = false;
        bool receiving = false;
        std::uint64_t received = 0;
        std::uint64_t total = 0;
        unsigned added = 0;
        std::string name;     // the song or skin being received
        std::string lastName; // the one `last` is about
        Result last = Result::None;
    };

    void reset();
    void pair();
    void begin(const std::string& name, std::uint64_t total);
    void receive(std::uint64_t bytes) { received.fetch_add(bytes, std::memory_order_relaxed); }
    void finish(Result result);
    // For an upload that was cut off because wireless is stopping.
    void cancel();
    void read(Snapshot& into) const;

private:
    mutable std::mutex mutex;
    Snapshot state;
    std::atomic<std::uint32_t> received{0}; // uploads are far below 4 GiB
};

}
