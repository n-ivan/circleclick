#pragma once

#include "gameplay/Coordinates.hpp"
#include "graphics/Backgrounds.hpp"
#include "graphics/HomeScene.hpp"
#include "graphics/HitSkin.hpp"
#include "graphics/FrameStats.hpp"
#include "graphics/GameplayView.hpp"
#include <citro2d.h>

namespace practice {

struct Application;
struct Slider;
struct Spinner;

C3D_RenderTarget* gameplayTarget(gfxScreen_t screen, gfx3dSide_t side = GFX_LEFT);

class Renderer {
public:
    explicit Renderer(const Application& application);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    bool ready() const { return buffer != nullptr && skin.ready(); }
    void updateBackgrounds() { backgrounds.update(app); }
    bool artworkSettled() const;
    void resetTiming() { timing = {}; stats[0] = 0; }
    void suspendArtwork() { backgrounds.suspend(); }
    bool manageCache(int limitMiB, bool clear);
    bool splash(C3D_RenderTarget* top, C3D_RenderTarget* bottom);
    void draw(C3D_RenderTarget* top, C3D_RenderTarget* bottom);

private:
    const Application& app;
    char stats[96]{};
    C2D_TextBuf buffer;
    FrameStats timing;
    hit::StrokeCache strokes;

    void label(float center, float row, const char* message, u32 color, float size = .48f);
    HitSkin skin;
    void cursor(bool top);
    void judgments(GameplayView view);
    void hitCircle(Point center, float size, u32 color, int number, bool next, float visibility);
    void approachRing(Point center, float size, u32 color);
    int notes(GameplayView view);
    void followPoints(GameplayView view, int first, int last);
    void spinner(GameplayView view, int remaining, const Spinner* spin, bool hidden);
    void spinnerHud(GameplayView view, int remaining, int duration, const Spinner* spin);
    void sliderBody(const Slider& path, int index, GameplayView view, u32 color, float size, int stencil, float visibility);
    void sliderTrack(const Slider& path, int index, GameplayView view, u32 color, float size, int stencil, float visibility);
    void flashlight(GameplayView view);
    void gameplayPrompt(bool top);
    void backdrop(GameplayView view, int dim);
    void sideMeters(float shift);
    void dashboard(bool top);
    void playfield(GameplayView view);
    const char* modeName() const;
    C2D_Font menuFont = nullptr;
    C2D_SpriteSheet art = nullptr;
    HomeScene homeScene;
    C3D_RenderTarget* rightEye = nullptr;
    bool triedStereo = false;
    Backgrounds backgrounds;
    void menuScreen(bool top, float eye = 0);
    void modsScreen(bool top);
    void settings();
    void progressionScreen(bool top);
    void storageScreen(bool top);
    void countdown(bool top);
    void results(StereoView view);
    void topScreen();
    void tablet();
    void batteryIndicator(bool playfield);
};

}
