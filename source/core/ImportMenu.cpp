#include "core/ImportMenu.hpp"
#include "graphics/Canvas.hpp"
#include "storage/Paths.hpp"
#include <algorithm>
#include <cstdio>

namespace practice {
namespace {
const char* filename(const std::string& path)
{
    return path.c_str() + (path.find_last_of('/') + 1);
}

const u32 cyan = C2D_Color32(23, 239, 246, 255);
const u32 slate = C2D_Color32(56, 59, 105, 255);
const u32 navy = C2D_Color32(15, 17, 51, 255);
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
        job.result = Import::importArchive(job.archives.paths[job.current], paths::songs,
                                           job.options, job.progress);
    }, this, 128 * 1024, 0x32, -1, false);
    if (!worker) {
        reports.emplace_back("Couldn't start import. Try restarting CircleClick.");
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
    if (R_FAILED(threadJoin(worker, 0)))
        return false;
    threadFree(worker);
    worker = nullptr;
    const char* label = "";
    switch (result.status) {
    case Import::Status::Imported: ++imported; label = "Added"; break;
    case Import::Status::Duplicate: ++skipped; label = "Skipped"; break;
    case Import::Status::Failed: ++failed; label = "Failed"; break;
    case Import::Status::Cancelled: label = "Cancelled"; break;
    }
    reports.emplace_back(std::string(label) + "   " + filename(archives.paths[current]));
    if (!result.message.empty())
        reports.push_back(result.message);
    ++current;
    if (!progress.cancelRequested && current < end) {
        startFile();
        if (worker)
            return false;
    }
    screen = Screen::Results;
    return imported > 0;
}

bool ImportMenu::update(Button button, bool tapped, int x, int y)
{
    bool back = button == Button::Back || (tapped && y >= 198);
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
        int delta = (button == Button::Down) - (button == Button::Up);
        if (tapped && y >= 48)
            delta = x < 160 ? -6 : 6;
        focus = std::clamp(focus + delta, 0, std::max(0, int(reports.size()) - 6));
        return false;
    }
    if (archives.paths.empty())
        return false;
    if (button == Button::Up || button == Button::Down)
        focus = (focus + (button == Button::Up ? 3 : 1)) % 4;
    if (tapped && y >= 34 && y < 190)
        focus = (y - 34) / 39;
    else if (button != Button::Confirm && button != Button::Left && button != Button::Right)
        return false;
    if (focus == 0) {
        int count = int(archives.paths.size()) + 1;
        choice = (choice + ((tapped ? x < 160 : button == Button::Left) ? count - 1 : 1)) % count;
    } else if (focus == 1) {
        options.skipVideo = !options.skipVideo;
    } else if (focus == 2) {
        options.skipStoryboard = !options.skipStoryboard;
    } else if (tapped || button == Button::Confirm) {
        first = current = choice ? choice - 1 : 0;
        end = choice ? choice : int(archives.paths.size());
        imported = skipped = failed = focus = 0;
        screen = Screen::Running;
        startFile();
    }
    return false;
}

void ImportMenu::draw(const Canvas& canvas) const
{
    char line[128];
    canvas.text("Import beatmaps", 160, 17, 22, 298, cyan, true);
    if (screen == Screen::Running) {
        std::snprintf(line, sizeof(line), "%d / %d", current - first + 1, end - first);
        canvas.text(line, 160, 51, 20, 300, cyan, true);
        canvas.text(filename(archives.paths[current]), 160, 81, 18, 296, 0xffffffff, true);
        float ratio = float(progress.completed) / Import::Progress::total;
        rounded(14, 108, 292, 10, 5, slate);
        if (ratio > 0)
            C2D_DrawRectSolid(14, 108, 0, 292 * ratio, 10, cyan);
        const char* phase = progress.cancelRequested ? "Stopping..." :
            progress.phase == Import::Phase::Extracting ? "Extracting files" :
            progress.phase == Import::Phase::Publishing ? "Adding to library" : "Checking archive";
        canvas.text(phase, 160, 144, 18, 296, cyan, true);
    } else if (screen == Screen::Results) {
        std::snprintf(line, sizeof(line), "%d added   %d skipped   %d failed", imported, skipped, failed);
        canvas.text(line, 160, 41, 17, 298, 0xffffffff, true);
        for (int i = 0; i < 6 && i + focus < int(reports.size()); ++i)
            canvas.text(reports[i + focus].c_str(), 12, 65 + 19 * i, 15, 296);
        if (reports.size() > 6)
            canvas.text("< Previous                 Next >", 160, 183, 16, 295, cyan, true);
    } else if (archives.paths.empty()) {
        canvas.text(archives.error.empty() ? "Copy .osz files to" : archives.error.c_str(),
                    160, 84, 18, 296, 0xffffffff, true);
        canvas.text("/circleclick/Import", 160, 114, 20, 296, cyan, true);
        canvas.text("Reopen this page to scan again", 160, 153, 16, 296, 0xffffffff, true);
    } else {
        std::snprintf(line, sizeof(line), "All archives (%u)", unsigned(archives.paths.size()));
        const char* labels[] = {choice ? filename(archives.paths[choice - 1]) : line,
            options.skipVideo ? "Videos    Skip" : "Videos    Keep",
            options.skipStoryboard ? "Storyboards    Skip" : "Storyboards    Keep", "A   Start import"};
        for (int i = 0; i < 4; ++i) {
            rounded(12, 35 + i * 39, 296, 35, 9, focus == i ? cyan : slate);
            canvas.text(labels[i], 160, 52 + i * 39, 17, i ? 276 : 236, focus == i ? navy : 0xffffffff, true);
        }
        canvas.text("<", 23, 52, 19, 18, focus == 0 ? navy : cyan);
        canvas.text(">", 284, 52, 19, 18, focus == 0 ? navy : cyan);
    }
    rounded(12, 199, 296, 33, 9, slate);
    canvas.text(screen == Screen::Running ? "B   Cancel" : "B   Back", 160, 215, 18, 280, 0xffffffff, true);
}

}
