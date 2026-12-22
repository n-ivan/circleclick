#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include <cstdio>

namespace practice {
namespace {

const u32 navy = C2D_Color32(15, 17, 51, 255);
const u32 slate = C2D_Color32(56, 59, 105, 255);
const u32 pink = C2D_Color32(248, 10, 100, 255);
const u32 cyan = C2D_Color32(23, 239, 246, 255);
const u32 white = C2D_Color32(255, 255, 255, 255);

std::string sizeText(std::uint64_t bytes, bool known = true)
{
    if (!known)
        return "Unavailable";
    char value[32];
    if (bytes >= 1024 * 1024)
        std::snprintf(value, sizeof(value), "%.1f MiB", bytes / (1024.0 * 1024));
    else if (bytes >= 1024)
        std::snprintf(value, sizeof(value), "%.1f KiB", bytes / 1024.0);
    else
        std::snprintf(value, sizeof(value), "%u B", unsigned(bytes));
    return value;
}

const char* confirmationTitle(Action action)
{
    switch (action) {
    case Action::CleanCache: return "Clean unused cache?";
    case Action::ClearCache: return "Clear artwork cache?";
    case Action::ResetSettings: return "Reset settings?";
    case Action::ResetScores: return "Reset scores?";
    case Action::ResetAppData: return "Delete all app data?";
    case Action::DeleteFolder: return "Delete song folder?";
    case Action::DeleteChart: return "Delete difficulty?";
    default: return "";
    }
}

const char* confirmationDetail(Action action)
{
    switch (action) {
    case Action::CleanCache: return "Remove stale artwork and enforce the limit.";
    case Action::ClearCache: return "Artwork rebuilds as you browse songs.";
    case Action::ResetSettings: return "Restore defaults for all settings.";
    case Action::ResetScores: return "Erase scores, history and stats. Keep collections.";
    case Action::ResetAppData: return "Import archives are kept. This cannot be undone.";
    case Action::DeleteFolder: return "Remove every file in this folder. Keep records.";
    case Action::DeleteChart: return "Remove only this chart file. Keep records.";
    default: return "";
    }
}

void rowButton(const Canvas& canvas, int x, int y, int width, int height, const char* label, bool focused)
{
    rounded(x, y, width, height, 7, focused ? pink : slate);
    canvas.text(label, x + width / 2, y + height / 2, 17, width - 14, white, true);
}

}

void Renderer::storageScreen(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& view = app.storage.view;
    const auto& storage = app.storage.files;
    if (view.screen == StorageView::Screen::Wireless) {
        const auto& wireless = app.wireless;
        bool starting = app.storage.busy();
        bool stopping = wireless.stopping();
        C2D_DrawRectSolid(0, 0, 0, top ? 400 : 320, 240, navy);
        if (top) {
            canvas.text("Wireless transfer", 22, 28, 29, 350, white);
            if (!starting && !stopping) {
                canvas.text("Open this address in a browser on the same Wi-Fi.", 22, 70, 16, 356, white);
                char address[40];
                std::snprintf(address, sizeof(address), "http://%s", wireless.address().c_str());
                canvas.text(address, 22, 101, 25, 356, cyan);
                canvas.text("Pairing code", 22, 155, 18, 356, white);
                canvas.text(wireless.pairingCode().c_str(), 22, 187, 33, 356, cyan);
            }
        } else {
            if (starting || stopping) {
                canvas.text(starting ? "Starting wireless transfer..." : "Stopping wireless transfer...",
                            160, 110, 20, 296, cyan, true);
            } else {
                canvas.text("Keep this screen open while transferring.", 160, 100, 17, 296, white, true);
                rowButton(canvas, 10, StorageView::footer, 100, 29, "B   Stop", false);
            }
        }
        return;
    }
    const auto* folder = view.screen == StorageView::Screen::Charts ? storage.find(view.folder) : nullptr;
    int count = view.count(storage);
    const auto* chart = folder && count ? &folder->charts[view.focus] : nullptr;
    if (top) {
        C2D_DrawRectSolid(0, 0, 0, 400, 240, navy);
        canvas.text("Storage", 22, 28, 29, 350, white);
        char detail[64];
        if (view.screen == StorageView::Screen::Folders && count) {
            const auto& selected = storage.folders[view.focus];
            canvas.text(selected.name.c_str(), 22, 68, 21, 356, cyan);
            std::snprintf(detail, sizeof(detail), "%zu difficulties   /   %d broken", selected.charts.size(), selected.broken);
            canvas.text(detail, 22, 94, 17, 356, white);
        } else if (folder) {
            canvas.text(folder->name.c_str(), 22, 68, 21, 356, cyan);
            if (chart) {
                canvas.text(chart->file.c_str(), 22, 94, 17, 356, white);
                if (chart->issue != StorageChart::Issue::None)
                    canvas.text(chart->issue == StorageChart::Issue::MissingAudio ? "Audio missing or empty" : "Invalid or unsupported chart",
                                22, 117, 16, 356, pink);
            }
        }
        const auto& usage = app.storage.usage;
        if (!view.browsing()) {
            struct Category { const char* name; std::uint64_t bytes; bool known; u32 color; };
            const Category categories[] = {
                {"Beatmaps", usage.songs, usage.songsKnown, cyan},
                {"Artwork cache", usage.cache, usage.cacheKnown, pink},
                {"Scores and stats", usage.scores, usage.scoresKnown, C2D_Color32(255, 191, 77, 255)},
                {"Settings", usage.settings, usage.settingsKnown, C2D_Color32(171, 140, 255, 255)},
                {"Import folder", usage.archives, usage.archivesKnown, C2D_Color32(97, 238, 159, 255)}
            };
            std::uint64_t total = 0;
            for (auto& item : categories)
                if (item.known)
                    total += item.bytes;
            float left = 22;
            int y = 82;
            C2D_DrawRectSolid(left, 51, 0, 356, 10, slate);
            for (auto& item : categories) {
                if (item.known && item.bytes) {
                    float width = 356.f * item.bytes / total;
                    C2D_DrawRectSolid(left, 51, 0, width, 10, item.color);
                    left += width;
                }
                C2D_DrawCircleSolid(27, y, 0, 4, item.color);
                canvas.text(item.name, 40, y, 17, 192, white);
                canvas.text(sizeText(item.bytes, item.known).c_str(), 304, y, 17, 144, white, true);
                y += 25;
            }
            canvas.text("SD free space", 40, 216, 18, 190, cyan);
            canvas.text(sizeText(usage.free, usage.freeKnown).c_str(), 304, 216, 18, 144, cyan, true);
            return;
        }
        canvas.text("Song files", 22, 154, 17, 230, white);
        canvas.text("Cache files", 22, 179, 17, 230, white);
        canvas.text("SD free space", 22, 204, 17, 230, white);
        canvas.text(sizeText(usage.songs, usage.songsKnown).c_str(), 288, 154, 17, 176, cyan, true);
        canvas.text(sizeText(usage.cache, usage.cacheKnown).c_str(), 288, 179, 17, 176, cyan, true);
        canvas.text(sizeText(usage.free, usage.freeKnown).c_str(), 288, 204, 17, 176, cyan, true);
        return;
    }
    C2D_DrawRectSolid(0, 0, 0, 320, 240, navy);
    if (app.storage.busy()) {
        canvas.text("Working…", 160, 116, 23, 300, cyan, true);
        return;
    }
    if (view.confirmation != Action::None) {
        canvas.text(confirmationTitle(view.confirmation), 160, 45, 24, 296, white, true);
        if (view.confirmation == Action::DeleteFolder && count)
            canvas.text(storage.folders[view.focus].name.c_str(), 160, 80, 18, 292, cyan, true);
        if (view.confirmation == Action::DeleteChart && chart)
            canvas.text(chart->file.c_str(), 160, 80, 18, 292, cyan, true);
        if (view.confirmation == Action::ResetAppData) {
            canvas.text("Erase all players, songs and cache", 160, 76, 18, 296, white, true);
            canvas.text("for both CIA and 3DSX.", 160, 94, 17, 296, cyan, true);
        }
        canvas.text(confirmationDetail(view.confirmation), 160, 115, 17, 296, white, true);
        rowButton(canvas, 20, 145, 135, 37, "Cancel", !view.confirmYes);
        rowButton(canvas, 165, 145, 135, 37, "Confirm", view.confirmYes);
        canvas.text("B   Cancel   /   A   Select", 160, 210, 16, 296, cyan, true);
        return;
    }

    auto screen = view.screen;
    const char* header = screen == StorageView::Screen::Folders ? "Song folders  /  Largest first" :
                         screen == StorageView::Screen::Charts ? "Difficulties  /  Largest first" :
                         screen == StorageView::Screen::Cache ? "Artwork cache" : "Manage storage";
    canvas.text(header, 11, 11, 15, 297, cyan);
    if (view.browsing() && !count)
        canvas.text(folder ? "No difficulties" : "No song folders", 160, 101, 21, 300, white, true);

    for (int index = view.first; index < std::min(count, view.first + StorageView::rows); ++index) {
        int y = StorageView::top + (index - view.first) * StorageView::step;
        rounded(10, y, 300, StorageView::step - 3, 6, index == view.focus ? pink : slate);
        if (screen == StorageView::Screen::Overview) {
            const char* labels[] = {"Artwork cache", "Manage beatmaps", "Import songs",
                                    "Wireless transfer", "Reset settings", "Reset scores",
                                    "Delete all app data"};
            static_assert(std::size(labels) == std::size(StorageView::overview));
            canvas.text(labels[index], 20, y + 10, 18, 280, white);
        } else if (screen == StorageView::Screen::Cache) {
            const char* labels[] = {"Cache limit", "Clean unused cache", "Clear artwork cache"};
            canvas.text(labels[index], 20, y + 10, 18, 205, white);
            if (index == 0) {
                char limit[32];
                if (app.controls.cacheMiB)
                    std::snprintf(limit, sizeof(limit), "<  %d MiB  >", app.controls.cacheMiB);
                else
                    std::snprintf(limit, sizeof(limit), "<  RAM only  >");
                canvas.text(limit, 242, y + 10, 18, 116, white, true);
            }
        } else {
            const auto& name = folder ? folder->charts[index].name : storage.folders[index].name;
            auto bytes = folder ? folder->charts[index].bytes : storage.folders[index].bytes;
            bool broken = folder ? folder->charts[index].issue != StorageChart::Issue::None : storage.folders[index].broken > 0;
            canvas.text(name.c_str(), 20, y + 10, 17, broken ? 156 : 200, white);
            if (broken)
                canvas.text("Broken", 204, y + 10, 13, 48, cyan, true);
            canvas.text(sizeText(bytes).c_str(), 267, y + 10, 14, 69, white, true);
        }
    }
    if (count > StorageView::rows) {
        float height = (StorageView::bottom - StorageView::top) * float(StorageView::rows) / count;
        float pos = StorageView::top + (StorageView::bottom - StorageView::top - height) *
                    view.first / (count - StorageView::rows);
        C2D_DrawRectSolid(314, pos, 0, 3, std::max(5.f, height), cyan);
    }
    rowButton(canvas, 10, StorageView::footer, 100, 29, "B   Back", false);
    if (view.browsing() && count)
        rowButton(canvas, 177, StorageView::footer, 133, 29, folder ? "X   Delete chart" : "X   Delete folder", false);
    const char* message = app.storage.message ? app.storage.message :
                          app.storage.incomplete() && view.browsing() ? "Some folders could not be read" : nullptr;
    if (message)
        canvas.text(message, 160, 234, 12, 300, cyan, true);
}

}
