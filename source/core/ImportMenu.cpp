#include "core/ImportMenu.hpp"
#include "core/StorageView.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include "storage/Paths.hpp"
#include <algorithm>
#include <cstdio>

namespace practice {
namespace {
const char* filename(const std::string& path)
{
    return path.c_str() + (path.find_last_of('/') + 1);
}

using namespace palette;

// Rows are label and value, then Start import on its own.
constexpr int rowTop = 36, rowStep = 37, rowHeight = 33;
constexpr int startTop = 153, startHeight = 36;
constexpr int pageTop = 169, pageHeight = 25;
constexpr int shownReports = 6;

// Long errors go on several lines instead of shrinking.
void addWrapped(std::vector<std::string>& lines, std::string message)
{
    constexpr std::size_t width = 42;
    while (message.size() > width) {
        auto cut = message.rfind(' ', width);
        if (cut == std::string::npos || !cut)
            break;
        lines.push_back(message.substr(0, cut));
        message.erase(0, cut + 1);
    }
    lines.push_back(std::move(message));
}

bool footerTap(int x, int y)
{
    return x >= 10 && x < 110 && y >= StorageView::footer && y < StorageView::footer + StorageView::footerHeight;
}
}

ImportMenu::~ImportMenu()
{
    if (worker) {
        cancel();
        threadJoin(worker, UINT64_MAX);
        threadFree(worker);
    }
}

void ImportMenu::open()
{
    archives = Import::scanArchives(paths::inbox);
    choice = 0;
    focus = 0;
    screen = Screen::Options;
}

void ImportMenu::startFile()
{
    progress.phase = Import::Phase::Idle;
    progress.completed = 0;
    progress.cancelRequested = false;
    worker = threadCreate([](void* context) {
        auto& job = *static_cast<ImportMenu*>(context);
        const auto& archive = job.archives.paths[job.current];
        job.result = Import::importArchive(archive, Import::isSkin(archive) ? paths::skins : paths::songs,
                                           job.options, job.progress);
    }, this, 128 * 1024, 0x32, -1, false);
    if (!worker) {
        addWrapped(reports, "Couldn't start import. Try restarting CircleClick.");
        ++failed;
        screen = Screen::Results;
    }
}

void ImportMenu::cancel()
{
    progress.cancelRequested = true;
}

bool ImportMenu::poll()
{
    if (threadJoin(worker, 0) != 0)
        return false;
    threadFree(worker);
    worker = nullptr;
    const char* label = "";
    switch (result.status) {
    case Import::Status::Imported:
        ++imported;
        skinAdded |= Import::isSkin(archives.paths[current]);
        label = "Added";
        break;
    case Import::Status::Duplicate: ++skipped; label = "Skipped"; break;
    case Import::Status::Failed: ++failed; label = "Failed"; break;
    case Import::Status::Cancelled: label = "Cancelled"; break;
    }
    reports.emplace_back(std::string(label) + "   " + filename(archives.paths[current]));
    if (!result.message.empty())
        addWrapped(reports, result.message);
    ++current;
    if (!progress.cancelRequested && current < end) {
        startFile();
        if (worker)
            return false;
    }
    if (skinAdded)
        addWrapped(reports, "Choose skins in Settings > Gameplay.");
    screen = Screen::Results;
    return imported > 0;
}

bool ImportMenu::update(Button button, bool tapped, int x, int y)
{
    bool back = button == Button::Back || (tapped && footerTap(x, y));
    if (screen == Screen::Running) {
        if (back)
            cancel();
        return poll();
    }
    if (back) {
        archives = {};
        reports.clear();
        screen = Screen::Closed;
        return false;
    }
    if (screen == Screen::Results) {
        int delta = (button == Button::Down) - (button == Button::Up) +
                    shownReports * ((button == Button::Next) - (button == Button::Previous));
        if (tapped && y >= pageTop && y < pageTop + pageHeight) {
            if (x >= 12 && x < 156)
                delta = -shownReports;
            else if (x >= 164 && x < 308)
                delta = shownReports;
        }
        focus = std::clamp(focus + delta, 0, std::max(0, int(reports.size()) - shownReports));
        return false;
    }
    if (archives.paths.empty())
        return false;
    if (button == Button::Up || button == Button::Down)
        focus = (focus + (button == Button::Up ? 3 : 1)) % 4;
    if (tapped) {
        if (x < 12 || x >= 308)
            return false;
        if (y >= startTop && y < startTop + startHeight)
            focus = 3;
        else if (y >= rowTop && y < rowTop + 3 * rowStep && (y - rowTop) % rowStep < rowHeight)
            focus = (y - rowTop) / rowStep;
        else
            return false;
    } else if (button != Button::Confirm && button != Button::Left && button != Button::Right) {
        return false;
    }
    if (focus == 0) {
        int count = int(archives.paths.size()) + 1;
        // Tapping the left half of the value goes back, as does Left.
        choice = (choice + ((tapped ? x < 193 : button == Button::Left) ? count - 1 : 1)) % count;
    } else if (focus == 1) {
        options.skipVideo = !options.skipVideo;
    } else if (focus == 2) {
        options.skipStoryboard = !options.skipStoryboard;
    } else if (tapped || button == Button::Confirm) {
        first = current = choice ? choice - 1 : 0;
        end = choice ? choice : int(archives.paths.size());
        imported = skipped = failed = focus = 0;
        skinAdded = false;
        screen = Screen::Running;
        startFile();
    }
    return false;
}

void ImportMenu::draw(const Canvas& canvas) const
{
    char line[128];
    canvas.text("Import songs and skins", 160, 17, 22, 298, cyan, true);
    if (screen == Screen::Running) {
        std::snprintf(line, sizeof(line), "%d / %d", current - first + 1, end - first);
        canvas.text(line, 160, 51, 20, 300, cyan, true);
        canvas.name(filename(archives.paths[current]), 160, 81, 18, 296, white, true);
        float ratio = float(progress.completed) / Import::Progress::total;
        rounded(14, 108, 292, 10, 5, slate);
        if (ratio > 0)
            C2D_DrawRectSolid(14, 108, 0, 292 * ratio, 10, cyan);
        const char* phase = progress.cancelRequested ? "Stopping..." :
            progress.phase == Import::Phase::Extracting ? "Extracting files" :
            progress.phase == Import::Phase::Publishing ? "Finishing" : "Checking archive";
        canvas.text(phase, 160, 144, 18, 296, cyan, true);
    } else if (screen == Screen::Results) {
        std::snprintf(line, sizeof(line), "%d added   %d skipped   %d failed", imported, skipped, failed);
        canvas.text(line, 160, 41, 17, 298, white, true);
        for (int i = 0; i < shownReports && i + focus < int(reports.size()); ++i)
            canvas.name(reports[i + focus].c_str(), 12, 63 + 19 * i, 15, 296);
        if (int(reports.size()) > shownReports) {
            rounded(12, pageTop, 144, pageHeight, 7, slate);
            rounded(164, pageTop, 144, pageHeight, 7, slate);
            canvas.prompt({"L"}, "Previous", 84, pageTop + pageHeight / 2, 14, 130, white, true);
            canvas.prompt({"R"}, "Next", 236, pageTop + pageHeight / 2, 14, 130, white, true);
        }
    } else if (archives.paths.empty()) {
        std::vector<std::string> lines;
        addWrapped(lines, archives.error.empty() ? "Copy .osz or .osk files to" : archives.error);
        for (int i = 0; i < int(lines.size()) && i < 2; ++i)
            canvas.text(lines[i].c_str(), 160, 52 + 19 * i, 17, 296, white, true);
        canvas.text("/circleclick/Import", 160, 92, 20, 296, cyan, true);
        canvas.text("then open this page again.", 160, 118, 17, 296, white, true);
        canvas.text("Or use Wireless transfer in Storage:", 160, 156, 16, 296, lilac, true);
        canvas.text("no SD card copying needed.", 160, 175, 16, 296, lilac, true);
    } else {
        const char* labels[] = {"Files", "Videos", "Storyboards"};
        const char* values[] = {line, options.skipVideo ? "Skip" : "Keep", options.skipStoryboard ? "Skip" : "Keep"};
        std::snprintf(line, sizeof(line), "All (%u)", unsigned(archives.paths.size()));
        if (choice)
            values[0] = filename(archives.paths[choice - 1]);
        for (int i = 0; i < 3; ++i) {
            int y = rowTop + rowStep * i, center = y + rowHeight / 2;
            rounded(12, y, 296, rowHeight, 8, focus == i ? accent : slate);
            canvas.text(labels[i], 21, center, 18, i ? 150 : 56, white);
            if (i) {
                canvas.text(values[i], 242, center, 18, 116, white, true);
            } else {
                canvas.text("<", 88, center, 18, 12, white, true);
                canvas.name(values[i], 193, center, 17, 182, white, true);
                canvas.text(">", 298, center, 18, 12, white, true);
            }
        }
        rounded(12, startTop, 296, startHeight, 10, focus == 3 ? accent : slate);
        canvas.prompt({"A"}, "Start import", 160, startTop + startHeight / 2, 19, 270, white, true);
    }
    rounded(10, StorageView::footer, 100, StorageView::footerHeight, 7, slate);
    canvas.prompt({"B"}, screen == Screen::Running ? "Cancel" : "Back", 60,
                  StorageView::footer + StorageView::footerHeight / 2, 16, 86, white, true);
}

}
