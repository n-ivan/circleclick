#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include "core/Application.hpp"
#include <cstdio>

namespace practice {

using namespace palette;

void Renderer::wirelessScreen(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& wireless = app.wireless;
    const bool starting = app.storage.busy();
    const bool stopping = wireless.stopping();
    C2D_DrawRectSolid(0, 0, 0, top ? 400 : 320, 240, navy);
    if (top) {
        canvas.text("Wireless transfer", 22, 28, 29, 350, white);
        if (starting || stopping)
            return;
        canvas.text("Open this address in a browser on the same Wi-Fi.", 22, 70, 16, 356, white);
        char address[40];
        std::snprintf(address, sizeof(address), "http://%s", wireless.address().c_str());
        canvas.text(address, 22, 101, 25, 356, cyan);
        canvas.text("Pairing code", 22, 155, 18, 356, white);
        canvas.text(wireless.pairingCode().c_str(), 22, 187, 33, 356, cyan);
        return;
    }
    if (starting || stopping) {
        canvas.text(starting ? "Starting wireless transfer..." : "Stopping wireless transfer...",
                    160, 110, 20, 296, cyan, true);
        return;
    }
    canvas.text("Keep this screen open while transferring.", 160, 100, 17, 296, white, true);
    rounded(10, StorageView::footer, 100, 29, 7, slate);
    canvas.prompt({"B"}, "Stop", 60, StorageView::footer + 14, 17, 86, white, true);
}

}
