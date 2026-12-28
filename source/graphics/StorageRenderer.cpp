#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include "core/Application.hpp"
#include <cstdio>

namespace practice {
namespace {

using namespace palette;

std::string sizeText(std::uint64_t bytes, bool known = true)
{
    if (!known)
        return "Unavailable";
    char value[32];
    if (bytes >= 1024 * 1024 * 1024)
        std::snprintf(value, sizeof(value), "%.1f GB", bytes / (1024.0 * 1024 * 1024));
    else if (bytes >= 1024 * 1024)
        std::snprintf(value, sizeof(value), "%.1f MB", bytes / (1024.0 * 1024));
    else if (bytes >= 1024)
        std::snprintf(value, sizeof(value), "%.1f KB", bytes / 1024.0);
    else
        std::snprintf(value, sizeof(value), "%u B", unsigned(bytes));
    return value;
}

// Sizes line up on their right edge.
void sizeColumn(const Canvas& canvas, const std::string& value, float right, float center, float height,
                float limit, u32 color)
{
    C2D_Text parsed;
    C2D_TextFontParse(&parsed, canvas.font, canvas.buffer, value.c_str());
    float width = 0, rows = 0;
    C2D_TextGetDimensions(&parsed, 1, 1, &width, &rows);
    if (width > 0 && rows > 0)
        canvas.text(value.c_str(), right - width * std::min(height / rows, limit / width), center, height, limit, color);
}

const char* workingText(Action action)
{
    switch (action) {
    case Action::OpenStorage: return "Reading storage...";
    case Action::ManageBeatmaps: return "Reading songs...";
    case Action::DeleteChart:
    case Action::DeleteFolder:
    case Action::ResetAppData: return "Deleting...";
    case Action::CleanCache: return "Cleaning artwork...";
    case Action::ClearCache: return "Clearing artwork...";
    case Action::StorageBudget: return "Saving...";
    case Action::ResetSettings: return "Resetting settings...";
    case Action::ResetScores: return "Resetting scores...";
    default: return "Working...";
    }
}

const char* confirmationTitle(Action action)
{
    switch (action) {
    case Action::CleanCache: return "Clean unused cache?";
    case Action::ClearCache: return "Clear artwork cache?";
    case Action::ResetSettings: return "Reset settings?";
    case Action::ResetScores: return "Reset scores?";
    case Action::ResetAppData: return "Delete all app data?";
    case Action::DeleteFolder: return "Delete song?";
    case Action::DeleteChart: return "Delete difficulty?";
    default: return "";
    }
}

const char* confirmationDetail(Action action)
{
    switch (action) {
    case Action::CleanCache: return "Remove old artwork and apply the limit.";
    case Action::ClearCache: return "Artwork rebuilds as you browse songs.";
    case Action::ResetSettings: return "Restore defaults for all settings.";
    case Action::ResetScores: return "Erase scores, history and stats. Keep collections.";
    case Action::ResetAppData: return "Import files are kept. This cannot be undone.";
    case Action::DeleteFolder: return "Remove the whole song. Scores are kept.";
    case Action::DeleteChart: return "Remove only this difficulty. Scores are kept.";
    default: return "";
    }
}

const char* confirmationAccept(Action action)
{
    switch (action) {
    case Action::CleanCache: return "Clean";
    case Action::ClearCache: return "Clear";
    case Action::ResetSettings:
    case Action::ResetScores: return "Reset";
    default: return "Delete";
    }
}

}

void Renderer::storageScreen(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& view = app.storage.view;
    const auto& storage = app.storage.files;
    if (view.screen == StorageView::Screen::Wireless) {
        wirelessScreen(top);
        return;
    }
    const auto* folder = view.screen == StorageView::Screen::Charts ? storage.find(view.folder) : nullptr;
    int count = view.count(storage);
    const auto* chart = folder && count ? &folder->charts[view.focus] : nullptr;
    if (top) {
        C2D_DrawRectSolid(0, 0, 0, 400, 240, navy);
        canvas.text("Storage", 22, 28, 29, 350, white);
        // Nothing has been measured until the first read finishes.
        if (app.storage.working() == Action::OpenStorage)
            return;
        char detail[64];
        if (view.screen == StorageView::Screen::Folders && count) {
            const auto& selected = storage.folders[view.focus];
            canvas.name(selected.name.c_str(), 22, 68, 21, 356, cyan);
            std::snprintf(detail, sizeof(detail), "%zu %s   /   %d broken", selected.charts.size(),
                          selected.charts.size() == 1 ? "difficulty" : "difficulties", selected.broken);
            canvas.text(detail, 22, 94, 17, 356, white);
        } else if (folder) {
            canvas.name(folder->name.c_str(), 22, 68, 21, 356, cyan);
            if (chart) {
                canvas.name(chart->file.c_str(), 22, 94, 17, 356, white);
                if (chart->issue != StorageChart::Issue::None)
                    canvas.text(chart->issue == StorageChart::Issue::MissingAudio ? "Audio missing or empty" : "Invalid or unsupported difficulty",
                                22, 117, 16, 356, alert);
            }
        }
        const auto& usage = app.storage.usage;
        if (!view.browsing()) {
            struct Category { const char* name; std::uint64_t bytes; bool known; u32 color; };
            const Category categories[] = {
                {"Songs", usage.songs, usage.songsKnown, cyan},
                {"Skins", usage.skins, usage.skinsKnown, C2D_Color32(255, 131, 92, 255)},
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
                sizeColumn(canvas, sizeText(item.bytes, item.known), 378, y, 17, 130, white);
                y += 22;
            }
            canvas.text("SD free space", 40, 216, 18, 190, cyan);
            sizeColumn(canvas, sizeText(usage.free, usage.freeKnown), 378, 216, 18, 130, cyan);
            return;
        }
        canvas.text("All songs", 22, 154, 17, 230, white);
        canvas.text("Artwork cache", 22, 179, 17, 230, white);
        canvas.text("SD free space", 22, 204, 17, 230, white);
        sizeColumn(canvas, sizeText(usage.songs, usage.songsKnown), 378, 154, 17, 130, cyan);
        sizeColumn(canvas, sizeText(usage.cache, usage.cacheKnown), 378, 179, 17, 130, cyan);
        sizeColumn(canvas, sizeText(usage.free, usage.freeKnown), 378, 204, 17, 130, cyan);
        return;
    }
    C2D_DrawRectSolid(0, 0, 0, 320, 240, navy);
    if (app.storage.busy()) {
        canvas.text(workingText(app.storage.working()), 160, 116, 23, 300, cyan, true);
        return;
    }
    if (view.confirmation != Action::None) {
        canvas.text(confirmationTitle(view.confirmation), 160, 40, 24, 296, white, true);
        if (view.confirmation == Action::DeleteFolder && count)
            canvas.name(storage.folders[view.focus].name.c_str(), 160, 80, 18, 292, cyan, true);
        if (view.confirmation == Action::DeleteChart && chart)
            canvas.name(chart->name.c_str(), 160, 80, 18, 292, cyan, true);
        if (view.confirmation == Action::ResetAppData) {
            canvas.text("Erases all players, songs, skins and artwork", 160, 72, 17, 296, white, true);
            canvas.text("for both the CIA and 3DSX.", 160, 92, 17, 296, white, true);
        }
        canvas.text(confirmationDetail(view.confirmation), 160, 118, 17, 296,
                    view.confirmation == Action::ResetAppData ? alert : white, true);
        canvas.confirmation(145, confirmationAccept(view.confirmation), view.confirmYes);
        return;
    }

    auto screen = view.screen;
    if (screen == StorageView::Screen::Overview) {
        settingsTabs(canvas, app.menu, Menu::tabs);
    } else {
        const char* header = screen == StorageView::Screen::Folders ? "Songs  /  Largest first" :
                             screen == StorageView::Screen::Charts ? "Difficulties  /  Largest first" :
                             screen == StorageView::Screen::Cache ? "Artwork cache" : "Reset and delete";
        if (view.browsing())
            canvas.text(header, 11, 11, 15, 297, cyan);
        else
            canvas.text(header, 160, 20, 20, 296, white, true);
    }
    if (view.browsing() && !count)
        canvas.text(folder ? "No difficulties" : "No songs", 160, 99, 21, 300, white, true);

    const int step = view.rowStep(), height = step - 2;
    for (int index = view.first; index < std::min(count, view.first + StorageView::rows); ++index) {
        int y = view.rowTop() + (index - view.first) * step, center = y + height / 2;
        const bool danger = screen == StorageView::Screen::Reset ||
                            (screen == StorageView::Screen::Overview && index == StorageView::resetRow);
        rounded(10, y, 300, height, 6, index == view.focus ? accent : danger ? palette::danger : slate);
        if (screen == StorageView::Screen::Overview) {
            const char* labels[] = {"Wireless transfer", "Import songs and skins", "Manage songs",
                                    "Artwork cache", "Reset and delete"};
            static_assert(std::size(labels) == std::size(StorageView::overview));
            canvas.text(labels[index], 20, center, 18, 260, white);
            canvas.text(">", 296, center, 18, 12, white, true);
        } else if (screen == StorageView::Screen::Reset) {
            const char* labels[] = {"Reset settings", "Reset scores", "Delete all app data"};
            canvas.text(labels[index], 20, center, 18, 280, white);
        } else if (screen == StorageView::Screen::Cache) {
            const char* labels[] = {"Cache limit", "Clean unused cache", "Clear artwork cache"};
            canvas.text(labels[index], 20, center, 18, index ? 280 : 150, white);
            if (index == 0) {
                char limit[32];
                if (app.controls.cacheMiB)
                    std::snprintf(limit, sizeof(limit), "<  %d MB  >", app.controls.cacheMiB);
                else
                    std::snprintf(limit, sizeof(limit), "<  RAM only  >");
                canvas.text(limit, 242, center, 18, 116, white, true);
            }
        } else {
            const auto& name = folder ? folder->charts[index].name : storage.folders[index].name;
            auto bytes = folder ? folder->charts[index].bytes : storage.folders[index].bytes;
            bool broken = folder ? folder->charts[index].issue != StorageChart::Issue::None : storage.folders[index].broken > 0;
            canvas.name(name.c_str(), 20, center, 17, broken ? 164 : 212, white);
            if (broken)
                canvas.text("Broken", 212, center, 13, 44, cyan, true);
            sizeColumn(canvas, sizeText(bytes), 302, center, 14, 64, white);
        }
    }
    if (count > StorageView::rows) {
        float bar = (StorageView::bottom - StorageView::top) * float(StorageView::rows) / count;
        float pos = StorageView::top + (StorageView::bottom - StorageView::top - bar) *
                    view.first / (count - StorageView::rows);
        C2D_DrawRectSolid(314, pos, 0, 3, std::max(5.f, bar), cyan);
    }
    const int footer = StorageView::footer, center = footer + StorageView::footerHeight / 2;
    rounded(10, footer, 100, StorageView::footerHeight, 7, slate);
    canvas.prompt({"B"}, "Back", 60, center, 16, 86, white, true);
    if (screen == StorageView::Screen::Overview)
        canvas.prompt({"L", "R"}, "Change tab", 212, center, 15, 190, cyan, true);
    if (view.browsing() && count) {
        rounded(160, footer, 150, StorageView::footerHeight, 7, palette::danger);
        canvas.prompt({"X"}, folder ? "Delete difficulty" : "Delete song", 235, center, 15, 138, white, true);
    }
    const char* message = app.storage.message ? app.storage.message :
                          app.storage.incomplete() && view.browsing() ? "Some songs could not be read" : nullptr;
    if (message)
        canvas.text(message, 160, 188, 16, 300, cyan, true);
}

}
