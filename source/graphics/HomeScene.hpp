#pragma once

#include <citro2d.h>

namespace practice {

class HomeScene {
public:
    HomeScene();
    ~HomeScene();
    HomeScene(const HomeScene&) = delete;
    HomeScene& operator=(const HomeScene&) = delete;
    bool ready() const { return mesh != nullptr; }
    void draw(float eye);

private:
    struct Mesh;
    Mesh* mesh = nullptr;
    C2D_SpriteSheet art = nullptr;
    DVLB_s* shader = nullptr;
    shaderProgram_s program{};
    int projectionLocation = -1;
    int eyeLocation = -1;
    C3D_Tex letters{};
    void separateLetters(C2D_Image logo);
};

}
