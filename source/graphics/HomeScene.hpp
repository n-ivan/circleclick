#pragma once

#include "graphics/VinylModel.hpp"
#include <citro2d.h>

namespace practice {

class HomeScene {
public:
    HomeScene();
    ~HomeScene();
    HomeScene(const HomeScene&) = delete;
    HomeScene& operator=(const HomeScene&) = delete;
    bool ready() const { return mesh != nullptr; }
    void drawLogo() const;
    void draw(float eye, bool showLogo = true);

private:
    VinylModel record;
    struct Mesh;
    Mesh* mesh = nullptr;
    C2D_SpriteSheet art = nullptr;
    DVLB_s* shader = nullptr;
    shaderProgram_s program{};
    int projectionLocation = -1;
    int eyeLocation = -1;
};

}
