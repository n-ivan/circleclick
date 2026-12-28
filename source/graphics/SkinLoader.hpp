#pragma once

#include "graphics/SkinArt.hpp"
#include <3ds.h>
#include <atomic>
#include <optional>
#include <string>

namespace practice {

// Converts one skin at a time on a worker. Only the latest request is ever finished.
class SkinLoader {
public:
    SkinLoader() = default;
    SkinLoader(const SkinLoader&) = delete;
    SkinLoader& operator=(const SkinLoader&) = delete;
    ~SkinLoader() { suspend(); }

    // Call once per frame with the wanted skin's folder name, or an empty one for the built-in look.
    void update(const std::string& wanted);
    // Stops reading the SD card. The next update starts again if needed.
    void suspend();
    // Loads the current skin again, even if its name has not changed.
    void reload() { suspend(); known = false; }
    // The converted art, once.
    std::optional<SkinArt> take();
    bool settled(const std::string& wanted) const { return known && current == wanted; }
    // The current skin's folder is gone or has nothing to draw.
    bool missing() const { return known && failed; }

private:
    std::string current, loading;
    bool known = false, failed = false;
    Thread worker = nullptr;
    std::atomic<bool> cancel{false};
    SkinArt art;
    bool loaded = false;
    std::optional<SkinArt> finished;
};

}
