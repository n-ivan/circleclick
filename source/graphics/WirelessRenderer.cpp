#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include "core/Application.hpp"
#include <algorithm>
#include <cstdio>
#include <string>

namespace practice {

using namespace palette;
using Status = wireless::Status;

namespace {

void busyDots(float center)
{
    const auto lit = osGetTime() / 250 % 3;
    for (unsigned i = 0; i < 3; ++i)
        C2D_DrawCircleSolid(142 + 18 * i, center, 0, i == lit ? 6 : 4, i == lit ? cyan : slate);
}

void transferProgress(const Canvas& canvas, const Status::Snapshot& transfer)
{
    if (transfer.receiving) {
        canvas.name(transfer.song.c_str(), 160, 32, 20, 296, white, true);
        const auto received = std::min(transfer.received, transfer.total);
        C2D_DrawRectSolid(20, 56, 0, 280, 12, slate);
        C2D_DrawRectSolid(20, 56, 0, transfer.total ? 280.f * received / transfer.total : 0, 12, cyan);
        char size[40];
        std::snprintf(size, sizeof(size), "%.1f / %.1f MB", received / 1048576.0, transfer.total / 1048576.0);
        canvas.text(received == transfer.total ? "Saving..." : size, 160, 89, 18, 296, white, true);
    } else if (transfer.last != Status::Result::None) {
        const bool failed = transfer.last == Status::Result::Failed;
        canvas.name(transfer.lastSong.c_str(), 160, 40, 20, 296, white, true);
        canvas.text(failed ? "Couldn't add this song" :
                    transfer.last == Status::Result::Added ? "Added" : "Already there",
                    160, 72, 19, 296, failed ? alert : cyan, true);
    } else {
        canvas.text("Ready for songs", 160, 56, 23, 296, white, true);
    }
    if (transfer.added) {
        char count[32];
        std::snprintf(count, sizeof(count), "%u %s added", transfer.added, transfer.added == 1 ? "song" : "songs");
        canvas.text(count, 160, 122, 18, 296, white, true);
    }
    if (transfer.receiving && transfer.last == Status::Result::Failed) {
        // The next song can start at once, so keep the failure in view.
        const auto failed = "Couldn't add " + transfer.lastSong;
        canvas.name(failed.c_str(), 160, 148, 16, 296, alert, true);
    } else if (!transfer.receiving && transfer.last != Status::Result::None) {
        canvas.text("Ready for songs", 160, 148, 16, 296, lilac, true);
    }
}

}

void Renderer::wirelessScreen(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& wireless = app.wireless;
    const auto& transfer = wireless.transfer();
    const auto& view = app.storage.view;
    const bool starting = app.storage.busy();
    const bool finishing = !starting && wireless.finishing();
    const bool stopping = !starting && wireless.stopping();
    C2D_DrawRectSolid(0, 0, 0, top ? 400 : 320, 240, navy);
    if (top) {
        canvas.text("Wireless transfer", 22, 28, 29, 350, white);
        if (starting || stopping || finishing)
            return;
        char address[40];
        std::snprintf(address, sizeof(address), "http://%s", wireless.address().c_str());
        if (transfer.paired) {
            canvas.text("Browser paired", 200, 96, 36, 356, cyan, true);
            canvas.text("To pair another browser:", 22, 161, 16, 356, lilac);
            canvas.text(address, 22, 188, 20, 356, white);
            const auto code = "Pairing code " + wireless.pairingCode();
            canvas.text(code.c_str(), 22, 215, 20, 356, white);
            return;
        }
        canvas.text("Open this address in a browser on the same Wi-Fi.", 22, 70, 16, 356, white);
        canvas.text(address, 22, 101, 25, 356, cyan);
        canvas.text("Pairing code", 22, 155, 18, 356, white);
        canvas.text(wireless.pairingCode().c_str(), 22, 187, 33, 356, cyan);
        return;
    }
    if (finishing) {
        canvas.text("Reading songs...", 160, 110, 22, 296, cyan, true);
        return;
    }
    if (starting || stopping) {
        canvas.text(starting ? "Starting wireless transfer..." : "Stopping wireless transfer...",
                    160, 104, 20, 296, cyan, true);
        busyDots(140);
        return;
    }
    if (view.confirmation == Action::StopWireless) {
        canvas.text("Stop the transfer?", 160, 45, 24, 296, white, true);
        canvas.text(view.receiving ? "The song being sent won't be saved." : "That song has finished.",
                    160, 115, 17, 296, white, true);
        canvas.confirmation(145, "Stop", view.confirmYes);
        return;
    }
    if (transfer.paired)
        transferProgress(canvas, transfer);
    else
        canvas.text("Waiting for a browser...", 160, 80, 20, 296, cyan, true);
    canvas.text("Keep this screen open while transferring.", 160, 177, 16, 296, white, true);
    rounded(10, StorageView::footer, 100, 29, 7, slate);
    canvas.prompt({"B"}, "Stop", 60, StorageView::footer + 14, 17, 86, white, true);
}

}
