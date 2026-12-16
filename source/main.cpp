#include "core/Application.hpp"
#include "graphics/Renderer.hpp"

int main()
{
    bool new3ds = false;
    if (R_SUCCEEDED(APT_CheckNew3DS(&new3ds)) && new3ds)
        osSetSpeedupEnable(true);
    gfxInitDefault();
    bool mounted = R_SUCCEEDED(romfsInit());
    if (C3D_Init(2 * C3D_DEFAULT_CMDBUF_SIZE)) {
        // Citro2D shares one frame budget across both eyes and the lower screen.
        if (C2D_Init(2 * 6144)) {
            C2D_Prepare();
            auto top = practice::gameplayTarget(GFX_TOP);
            auto bottom = practice::gameplayTarget(GFX_BOTTOM);
            if (top && bottom) {
                practice::Application app{};
#ifndef CIRCLECLICK_CIA
                app.menu.fromLauncher = true;
#endif
                app.run(top, bottom);
            }
            C2D_Fini();
        }
        C3D_Fini();
    }
    if (mounted)
        romfsExit();
    gfxExit();
}
