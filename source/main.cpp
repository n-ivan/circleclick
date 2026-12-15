#include "core/Application.hpp"
#include <citro2d.h>

int main()
{
    gfxInitDefault();
    bool mounted = R_SUCCEEDED(romfsInit());
    if (C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
        if (C2D_Init(C2D_DEFAULT_MAX_OBJECTS)) {
            C2D_Prepare();
            auto top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
            auto bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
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
