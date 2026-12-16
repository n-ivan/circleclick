#pragma once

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
    bool settled(const std::string& path) const;
    C2D_Image get(const std::string& path);

private:
    struct Slot {
        std::string path;
        C3D_Tex texture{};
        bool ready = false;
    } slots[7];
    Tex3DS_SubTexture region{400, 240, 0, 1, 400.f / 512, 1 - 240.f / 256};
    Thread worker = nullptr;
    Slot* pending = nullptr;
    bool decoded = false;
    void load(Slot& slot, const std::string& path);
};

}
