#pragma once

#include <3ds.h>
#include <atomic>
#include <string>
#include <vector>
#include "storage/ChartIndex.hpp"
#include "wireless/Status.hpp"

namespace practice {

struct Beatmap;

class WirelessMode {
public:
    enum class Completion { Pending, Stopped, Failed };

    WirelessMode() = default;
    ~WirelessMode();
    WirelessMode(const WirelessMode&) = delete;
    WirelessMode& operator=(const WirelessMode&) = delete;

    const char* start(const std::vector<Beatmap>& songs);
    void requestStop() { stop = true; }
    // Call once per frame. After the server has ended, one call reports Pending with
    // finishing() set, so a frame can be drawn before the slow work that follows.
    Completion poll();
    Completion close();
    bool active() const { return worker != nullptr; }
    bool stopping() const { return stop; }
    bool finishing() const { return ended != Completion::Pending; }
    const wireless::Status::Snapshot& transfer() const { return shown; }
    const std::string& address() const { return host; }
    const std::string& pairingCode() const { return code; }

private:
    std::atomic<bool> stop{false};
    Thread worker = nullptr;
    u32* socBuffer = nullptr;
    int listener = -1;
    bool prioritized = false;
    std::string host, code, token;
    ChartIndex charts;
    wireless::Status status;
    wireless::Status::Snapshot shown;
    Completion ended = Completion::Pending;

    Completion finish(u64 timeout);
    void release();
};

}
