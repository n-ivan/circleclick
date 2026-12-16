#pragma once

#include "gameplay/Coordinates.hpp"
#include "graphics/Backgrounds.hpp"
#include "graphics/HomeScene.hpp"
#include "graphics/HitSkin.hpp"
#include "graphics/FrameStats.hpp"
#include <citro2d.h>

namespace practice {

struct Application;
struct Slider;

class Renderer {
public:
    explicit Renderer(const Application& application);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    bool ready() const { return buffer != nullptr && skin.ready(); }
    void updateBackgrounds() { backgrounds.update(app); }
    bool artworkSettled() const;
    void draw(C3D_RenderTarget* top, C3D_RenderTarget* bottom);

private:
    const Application& app;
    char stats[96]{};
    C2D_TextBuf buffer;
    FrameStats timing;

    void label(float center, float row, const char* message, u32 color, float size = .48f);
    HitSkin skin;
    void cursor(bool top);
    void judgments(bool top);
    void hitCircle(Point center, float size, u32 color, int number, bool next);
    void approachRing(Point center, float size, u32 color);
    void notes(bool top);
    void spinner(bool top, int remaining, int duration);
    void sliderBody(const Slider& path, int index, bool top, u32 color, float size);
    void backdrop(bool top, int dim);
    void sideMeters();
    void dashboard(bool top);
    void playfield(bool top);
    const char* modeName() const;
    C2D_Font menuFont = nullptr;
    C2D_SpriteSheet art = nullptr;
    HomeScene homeScene;
    C3D_RenderTarget* rightEye = nullptr;
    Backgrounds backgrounds;
    void menuScreen(bool top, float eye = 0);
    void results(bool top);
    void topScreen();
    void tablet();
};

}
