#pragma once

#include "gameplay/Coordinates.hpp"
#include "graphics/Backgrounds.hpp"
#include "graphics/HomeScene.hpp"
#include "graphics/HitSkin.hpp"
#include "graphics/VideoBackground.hpp"
#include "graphics/FrameStats.hpp"
#include "graphics/GameplayView.hpp"
#include <citro2d.h>

namespace practice {

struct Application;
struct Canvas;
struct Menu;
struct Slider;
struct Spinner;

C3D_RenderTarget* gameplayTarget(gfxScreen_t screen, gfx3dSide_t side = GFX_LEFT);
// The tab bar shared by Settings and the Storage overview.
void settingsTabs(const Canvas& canvas, const Menu& menu, int selected);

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
    void suspendArtwork() { video.suspend(); backgrounds.suspend(); }
    bool manageCache(int limitMiB, bool clear);
    void draw(C3D_RenderTarget* top, C3D_RenderTarget* bottom);

private:
    const Application& app;
    char stats[96]{};
    C2D_TextBuf buffer;
    FrameStats timing;
    hit::StrokeCache strokes;
    struct TrackTile {
        int index = -1;
        C3D_Tex texture{};
        C3D_RenderTarget* target = nullptr;
        struct Part {
            int x, y;
            Tex3DS_SubTexture region;
        };
        std::array<Part, std::tuple_size_v<hit::TrackBounds::Bands>> parts{};
        int count = 0;
    };
    std::vector<TrackTile> tracks;
    void prepareTracks(bool top);
    void paintTrack(const hit::Stroke& stroke, float shift, u32 color, float size, int stencil, float visibility);
    std::array<int, hit::StrokeCache::capacity> visible;
    int shown = 0;
    struct Dot { Point center; u32 color; };
    std::vector<Dot> dots;
    struct HitLabel {
        C2D_Text text;
        float width, height;
    };
    std::vector<HitLabel> labels;
    void hitLabel(int slot, int number, const char* message, Point center, float height, float limit, u32 shade, u32 color);

    void label(float center, float row, const char* message, u32 color, float size = .48f);
    C2D_Font menuFont = nullptr;
    HitSkin skin;
    void cursor(bool top);
    void judgments(GameplayView view);
    void hitCircle(int slot, Point center, float size, u32 color, int number, bool next, float visibility);
    void approachRing(Point center, float size, u32 color);
    int notes(GameplayView view);
    void prepareNotes(GameplayView view);
    void prepareDots(GameplayView view, int first, int last);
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
    C2D_SpriteSheet art = nullptr;
    HomeScene homeScene;
    C3D_RenderTarget* rightEye = nullptr;
    bool triedStereo = false;
    Backgrounds backgrounds;
    VideoBackground video;
    C2D_Image movieFrame{};
    void menuScreen(bool top, float eye = 0);
    void modsScreen(bool top);
    void settings();
    void progressionScreen(bool top);
    void storageScreen(bool top);
    void wirelessScreen(bool top);
    void countdown(bool top);
    void results(StereoView view);
    void topScreen();
    void tablet();
    void batteryIndicator(bool playfield);
};

}
