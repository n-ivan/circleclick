#pragma once

#include <3ds.h>
#include <atomic>
#include <string>
#include <vector>
#include "storage/ChartIndex.hpp"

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
    Completion poll();
    Completion close();
    bool active() const { return worker != nullptr; }
    bool stopping() const { return stop; }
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

    Completion finish(u64 timeout);
    void release();
};

}
