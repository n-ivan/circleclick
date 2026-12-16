#include "core/Application.hpp"
#include <citro2d.h>

static C3D_RenderTarget* gameplayTarget(gfxScreen_t screen)
{
    auto target = C3D_RenderTargetCreate(240, screen == GFX_TOP ? 400 : 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (target)
        C3D_RenderTargetSetOutput(target, screen, GFX_LEFT, GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
    return target;
}

int main()
{
    gfxInitDefault();
    bool mounted = R_SUCCEEDED(romfsInit());
    if (C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
        // Sixteen visible sliders can each use 260 path quads plus ticks, heads and text.
        if (C2D_Init(6144)) {
            C2D_Prepare();
            auto top = gameplayTarget(GFX_TOP);
            auto bottom = gameplayTarget(GFX_BOTTOM);
            if (top && bottom)
                practice::Application{}.run(top, bottom);
            C2D_Fini();
        }
        C3D_Fini();
    }
    if (mounted)
        romfsExit();
    gfxExit();
}
