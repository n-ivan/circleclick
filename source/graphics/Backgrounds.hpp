#pragma once

#include "graphics/ArtworkCache.hpp"
#include "graphics/ArtworkQueue.hpp"
#include "storage/Paths.hpp"
#include <atomic>
#include <citro2d.h>
#include <string>

namespace practice {

struct Application;

class Backgrounds {
public:
    Backgrounds() = default;
    Backgrounds(const Backgrounds&) = delete;
    Backgrounds& operator=(const Backgrounds&) = delete;
    ~Backgrounds();
    void update(const Application& app);
    void suspend();
    bool manageCache(const std::vector<Beatmap>& songs, int limitMiB, bool clear);
    bool settled(const std::string& path) const;
    C2D_Image get(const std::string& path);
    C2D_Image preview(bool previous);
    float opacity() const { return float(queue.fade.frame) / ArtworkFade::duration; }

private:
    ArtworkQueue queue;
    ArtworkCache disk{paths::root};
    struct Slot {
        C3D_Tex texture{};
        bool ready = false;
    } slots[ArtworkQueue::capacity];
    Tex3DS_SubTexture region{400, 240, 0, 1, 400.f / 512, 1 - 240.f / 256};
    Thread worker = nullptr;
    int pending = -1;
    std::atomic<bool> cancel{false};
    std::atomic<bool> decoded{false};
    std::string source;
    size_t idleIndex = 0;
    int idleFrames = 0;
    void service(const Application& app);
    void load(const std::string& path);
    void startWorker(const std::string& path, int slot);
    void decode();
};

}
