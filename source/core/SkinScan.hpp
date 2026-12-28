#pragma once

#include <3ds.h>
#include <atomic>
#include <optional>
#include <string>
#include <vector>

namespace practice {

// Finds the skins worth listing on a worker, because looking inside each folder is slow.
class SkinScan {
public:
    SkinScan() = default;
    SkinScan(const SkinScan&) = delete;
    SkinScan& operator=(const SkinScan&) = delete;
    ~SkinScan() { stop(); }

    void start();
    // Stops reading the SD card and drops the result.
    void stop();
    // The names, once, when the scan has finished.
    std::optional<std::vector<std::string>> take();

private:
    Thread worker = nullptr;
    std::atomic<bool> cancel{false};
    std::vector<std::string> names;
};

}
