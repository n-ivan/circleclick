#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "graphics/Palette.hpp"
#include "core/Application.hpp"
#include "gameplay/Mods.hpp"
#include <cstdio>

namespace practice {
namespace {

using namespace palette;

std::string modsName(const Result& result)
{
    auto label = modLabel(result.mods);
    return label.empty() ? "NM" : label;
}

const char* songPath(const std::string& path)
{
    auto start = path.find("/Songs/");
    return start == std::string::npos ? path.c_str() : path.c_str() + start + 7;
}

void footerButton(const Canvas& canvas, int x, int width, const char* button, const char* label)
{
    rounded(x, Menu::footerTop, width, Menu::footerHeight, 6, slate);
    canvas.prompt({button}, label, x + width / 2, Menu::footerTop + Menu::footerHeight / 2, 14, width - 8, white, true);
}

// A D-pad with the arm that turns the page lit.
void pageButton(int x, int direction, bool active)
{
    rounded(x, Menu::footerTop, Menu::pageWidth, Menu::footerHeight, 6, active ? slate : dark);
    float column = x + Menu::pageWidth / 2, row = Menu::footerTop + Menu::footerHeight / 2;
    u32 pad = active ? lilac : slate;
    C2D_DrawRectSolid(column - 10, row - 3.5f, 0, 20, 7, pad);
    C2D_DrawRectSolid(column - 3.5f, row - 10, 0, 7, 20, pad);
    C2D_DrawRectSolid(direction < 0 ? column - 10 : column + 3, row - 3.5f, 0, 7, 7, active ? cyan : pad);
}

void panelHeader(const Canvas& canvas, const char* title, const char* subtitle)
{
    C2D_DrawRectSolid(17, 17, 0, 3, 48, cyan);
    canvas.name(title, 28, 30, 28, 350);
    canvas.name(subtitle, 29, 56, 16, 349, lilac);
}

void metric(const Canvas& canvas, int x, int y, const char* value, const char* caption)
{
    rounded(x, y, 113, 70, 8, dark);
    canvas.text(value, x + 56, y + 23, 29, 102, cyan, true);
    canvas.text(caption, x + 56, y + 53, 14, 102, lilac, true);
}

void scoreDetail(const Canvas& canvas, const Result& result, const char* caption)
{
    char line[72];
    rounded(18, 82, 364, 121, 10, dark);
    C2D_DrawCircleSolid(68, 136, 0, 34, result.rank == Rank::Failed ? alert : cyan);
    C2D_DrawCircleSolid(68, 136, 0, 31, dark);
    canvas.text(rankName(result.rank), 68, 136, 38, 60, white, true);
    std::snprintf(line, sizeof(line), "%d", result.score);
    canvas.text(line, 117, 114, 36, 246);
    std::snprintf(line, sizeof(line), "%.2f%% accuracy   /   %dx combo", result.accuracy / 100., result.combo);
    canvas.text(line, 118, 150, 20, 245, cyan);
    auto mods = modsName(result);
    std::snprintf(line, sizeof(line), "%s   /   %s", mods.c_str(), caption);
    canvas.name(line, 118, 179, 16, 247, lilac);
}

void emptyDetail(const Canvas& canvas, const char* title, const char* advice)
{
    rounded(18, 82, 364, 121, 10, dark);
    canvas.text(title, 200, 125, 25, 340, white, true);
    canvas.text(advice, 200, 164, 17, 340, lilac, true);
}

void collectionDetail(const Canvas& canvas, const Application& app)
{
    const auto& menu = app.menu;
    const auto& files = app.collectionSongs();
    const char* name = menu.openedCollection < 0 ? "Favourites" : app.profile.collections()[menu.openedCollection].name.c_str();
    char line[80];
    std::snprintf(line, sizeof(line), "%u saved %s", unsigned(files.size()), files.size() == 1 ? "song" : "songs");
    panelHeader(canvas, name, line);
    int index = menu.selected();
    int member = menu.progressionRow - menu.collectionActions();
    if (member >= 0) {
        canvas.text("SAVED SONG", 22, 103, 15, 350, cyan);
        canvas.name(songPath(files[member]), 22, 139, 26, 352);
        canvas.prompt({"A"}, "Remove from this collection", 22, 180, 16, 352, lilac);
    } else if (index >= 0) {
        const auto& map = app.songs[index];
        canvas.text("SELECTED IN LIBRARY", 22, 103, 15, 350, cyan);
        canvas.name(map.title.c_str(), 22, 136, 27, 352);
        bool contains = std::binary_search(files.begin(), files.end(), map.audio);
        canvas.text(contains ? "In this collection" : "Available to add", 22, 172, 17, 352, lilac);
    } else {
        canvas.text("Songs you add are listed below.", 22, 123, 19, 352, lilac);
    }
}

void statsDetail(const Canvas& canvas, const Application& app)
{
    const auto& menu = app.menu;
    const auto& totals = app.profile.totals;
    char line[80];
    if (menu.progressionTab == Menu::History) {
        if (app.profile.history().empty()) {
            panelHeader(canvas, "Play history", "Recent clears and failed attempts");
            emptyDetail(canvas, "No attempts yet", "Play a song to start your history");
            return;
        }
        const auto& play = app.profile.history()[menu.progressionRow];
        std::snprintf(line, sizeof(line), "Attempt %u   /   %u:%02u played", play.play, play.elapsed / 60000, play.elapsed / 1000 % 60);
        panelHeader(canvas, play.label.empty() ? songPath(play.path) : play.label.c_str(), line);
        scoreDetail(canvas, play.result, play.result.rank == Rank::Failed ? "Failed attempt" : "Clear");
        return;
    }
    if (menu.progressionTab == Menu::Achievements) {
        const auto awards = achievements(totals);
        const auto& award = awards[menu.progressionRow];
        panelHeader(canvas, award.title, award.goal);
        rounded(18, 88, 364, 112, 10, dark);
        canvas.text(award.unlocked() ? "UNLOCKED" : "IN PROGRESS", 200, 111, 21, 340, award.unlocked() ? cyan : lilac, true);
        C2D_DrawRectSolid(44, 141, 0, 312, 7, slate);
        auto done = std::min(award.current, award.target);
        if (done)
            C2D_DrawRectSolid(44, 141, 0, 312.f * done / award.target, 7, cyan);
        std::snprintf(line, sizeof(line), "%u / %u", done, award.target);
        canvas.text(line, 200, 173, 18, 320, white, true);
        return;
    }
    panelHeader(canvas, app.player.name.c_str(), app.player.guest ? "Guest session only" : "Lifetime stats");
    std::snprintf(line, sizeof(line), "%u", totals.plays);
    metric(canvas, 18, 82, line, "ATTEMPTS");
    std::snprintf(line, sizeof(line), "%u", totals.clears);
    metric(canvas, 143, 82, line, "CLEARS");
    std::snprintf(line, sizeof(line), "%.2f%%", totals.accuracy());
    metric(canvas, 268, 82, line, "ACCURACY");
    auto minutes = static_cast<unsigned long long>(totals.milliseconds / 60000);
    std::snprintf(line, sizeof(line), "%lluh %02llum %02us played", minutes / 60, minutes % 60,
                  unsigned(totals.milliseconds / 1000 % 60));
    canvas.text(line, 200, 182, 23, 358, lilac, true);
}

void recordsDetail(const Canvas& canvas, const Application& app)
{
    const auto& menu = app.menu;
    if (menu.progressionTab == Menu::Collections) {
        panelHeader(canvas, "Collections", "Organize songs across all their difficulties");
        int index = menu.selected();
        if (index >= 0) {
            canvas.text("SELECTED IN LIBRARY", 22, 98, 15, 352, cyan);
            canvas.name(app.songs[index].title.c_str(), 22, 128, 27, 352);
        }
        canvas.text("Open a collection to browse or manage its songs.", 22, 171, 18, 352, lilac);
        return;
    }
    auto index = menu.selected();
    if (index < 0) {
        panelHeader(canvas, "Records", "Scores for one difficulty");
        emptyDetail(canvas, "No songs to show", "Add songs or clear the Library filters");
        return;
    }
    const auto& map = app.songs[index];
    panelHeader(canvas, map.title.c_str(), map.version.c_str());
    const auto& entry = app.libraryRecord();
    if (menu.progressionTab == Menu::Miis) {
        if (app.leaderboard.empty()) {
            emptyDetail(canvas, "No Mii clears yet", app.player.guest ? "Switch to a Mii on Home to rank here" :
                                                                       "Clear this difficulty to rank here");
        } else {
            const auto& row = app.leaderboard[menu.progressionRow];
            scoreDetail(canvas, row.result, row.player.name.c_str());
        }
        return;
    }
    bool mine = menu.progressionTab == Menu::MyScores;
    const auto& scores = mine ? entry.top : entry.byMods;
    if (scores.empty()) {
        emptyDetail(canvas, mine ? "No scores yet" : "No mod scores yet",
                    mine ? "Clear this difficulty to set a score" : "Clear with any mods to set their best");
        return;
    }
    const auto& score = scores[menu.progressionRow];
    scoreDetail(canvas, score, mine ? app.player.name.c_str() : "Best for this mod set");
}

void listRow(const Canvas& canvas, int y, bool selected, const char* title, const char* detail, const char* status)
{
    rounded(Menu::progressionLeft, y, Menu::progressionWidth, Menu::progressionHeight, 5, selected ? slate : dark);
    if (selected)
        C2D_DrawRectSolid(10, y + 4, 0, 2, 20, cyan);
    bool sub = detail && *detail;
    int limit = status ? 209 : 282;
    canvas.name(title, 17, y + (sub ? 8 : 14), 16, limit);
    if (sub)
        canvas.name(detail, 17, y + 21, 12, limit, lilac);
    if (status)
        canvas.text(status, 267, y + 14, 14, 76, selected ? cyan : lilac, true);
}

void collectionRow(const Canvas& canvas, const Application& app, int index, int y)
{
    const auto& menu = app.menu;
    bool selected = index == menu.progressionRow;
    const auto& files = app.collectionSongs();
    if (index == 0) {
        bool showing = menu.openedCollection < 0 ? menu.filter == Filter::Favourites :
                       menu.collectionFilter == app.profile.collections()[menu.openedCollection].name;
        listRow(canvas, y, selected, "Show in Library", nullptr, showing ? "Showing" : nullptr);
    } else if (index == 1) {
        int chart = menu.selected();
        bool member = chart >= 0 && std::binary_search(files.begin(), files.end(), app.songs[chart].audio);
        listRow(canvas, y, selected, member ? "Remove selected song" : "Add selected song",
                chart >= 0 ? app.songs[chart].title.c_str() : "Pick a song in the Library first", member ? "Remove" : "Add");
    } else if (menu.openedCollection >= 0 && index < menu.collectionActions()) {
        listRow(canvas, y, selected, index == 2 ? "Rename collection" : "Delete collection", nullptr, nullptr);
    } else {
        listRow(canvas, y, selected, songPath(files[index - menu.collectionActions()]), nullptr, "Remove");
    }
}

void overviewRows(const Canvas& canvas, const Application& app)
{
    const auto& menu = app.menu;
    const auto& totals = app.profile.totals;
    char lines[5][96];
    std::snprintf(lines[0], sizeof(lines[0]), "Difficulties cleared   %u", totals.chartsCleared);
    std::snprintf(lines[1], sizeof(lines[1]), "SS clears   %u     /     Modded clears   %u", totals.perfectClears, totals.moddedClears);
    std::snprintf(lines[2], sizeof(lines[2]), "%dx longest combo", totals.combo);
    std::snprintf(lines[3], sizeof(lines[3]), "Songs   %u     /     Difficulties   %u", unsigned(menu.groups.size()), unsigned(app.songs.size()));
    std::snprintf(lines[4], sizeof(lines[4]), "%d circle%s   /   %d slider%s   /   %d spinner%s",
                  menu.circles, menu.circles == 1 ? "" : "s",
                  menu.sliders, menu.sliders == 1 ? "" : "s",
                  menu.spinners, menu.spinners == 1 ? "" : "s");
    for (int index = 0; index < 5; ++index)
        listRow(canvas, Menu::progressionTop + index * Menu::progressionStep, false, lines[index], nullptr, nullptr);
}

void progressionRows(const Canvas& canvas, const Application& app)
{
    const auto& menu = app.menu;
    bool noRows = menu.progressionCount == 0;
    if (noRows && menu.page == Page::Stats && menu.progressionTab == Menu::Overview) {
        overviewRows(canvas, app);
    } else if (noRows) {
        // The top screen says why; keep the list's shape here.
        for (int index = 0; index < Menu::progressionPageSize; ++index)
            rounded(Menu::progressionLeft, Menu::progressionTop + index * Menu::progressionStep,
                    Menu::progressionWidth, Menu::progressionHeight, 5, dark);
    }
    int first = menu.progressionFirst();
    for (int index = first; index < std::min(menu.progressionCount, first + Menu::progressionPageSize); ++index) {
        int y = Menu::progressionTop + (index - first) * Menu::progressionStep;
        bool focused = index == menu.progressionRow;
        char title[96], detail[96], status[64];
        if (menu.page == Page::Collection) {
            collectionRow(canvas, app, index, y);
        } else if (menu.page == Page::Stats && menu.progressionTab == Menu::History) {
            const auto& play = app.profile.history()[index];
            auto mods = modsName(play.result);
            std::snprintf(detail, sizeof(detail), "#%u   /   %s   /   %.2f%%", play.play, mods.c_str(), play.result.accuracy / 100.);
            std::snprintf(status, sizeof(status), "%s   %d", rankName(play.result.rank), play.result.score);
            listRow(canvas, y, focused, play.label.empty() ? songPath(play.path) : play.label.c_str(), detail, status);
        } else if (menu.page == Page::Stats && menu.progressionTab == Menu::Achievements) {
            const auto awards = achievements(app.profile.totals);
            const auto& award = awards[index];
            std::snprintf(status, sizeof(status), "%u / %u", std::min(award.current, award.target), award.target);
            listRow(canvas, y, focused, award.title, award.goal, award.unlocked() ? "Unlocked" : status);
        } else if (menu.progressionTab == Menu::Collections) {
            bool favourites = index == 1;
            const char* name = index == 0 ? "All songs" : favourites ? "Favourites" : app.profile.collections()[index - 2].name.c_str();
            if (index == 0) {
                bool all = menu.filter == Filter::All && menu.collectionFilter.empty();
                listRow(canvas, y, focused, name, "Show every song in the Library", all ? "Showing" : "Show all");
            } else {
                size_t count = favourites ? app.profile.favouriteSongs().size() : app.profile.collections()[index - 2].songs.size();
                std::snprintf(detail, sizeof(detail), "%u %s", unsigned(count), count == 1 ? "song" : "songs");
                bool showing = favourites ? menu.filter == Filter::Favourites : menu.collectionFilter == name;
                listRow(canvas, y, focused, name, detail, showing ? "Showing" : "Open");
            }
        } else {
            if (menu.progressionTab == Menu::Miis) {
                const auto& row = app.leaderboard[index];
                const auto& best = row.result;
                std::snprintf(title, sizeof(title), "%d.  %s", index + 1, row.player.name.c_str());
                std::snprintf(detail, sizeof(detail), "%s%d pts   /   %.2f%%   /   %dx",
                              row.player.id == app.player.id ? "You   /   " : "", best.score,
                              best.accuracy / 100., best.combo);
                std::snprintf(status, sizeof(status), "%s  %s", rankName(best.rank), modsName(best).c_str());
                listRow(canvas, y, focused, title, detail, status);
                continue;
            }
            const auto& entry = app.libraryRecord();
            const auto& result = (menu.progressionTab == Menu::MyScores ? entry.top : entry.byMods)[index];
            auto mods = modsName(result);
            if (menu.progressionTab == Menu::MyScores) {
                std::snprintf(title, sizeof(title), "%d.   %d pts", index + 1, result.score);
                std::snprintf(detail, sizeof(detail), "%.2f%%   /   %dx", result.accuracy / 100., result.combo);
                std::snprintf(status, sizeof(status), "%s  %s", rankName(result.rank), mods.c_str());
            } else {
                std::snprintf(title, sizeof(title), "%s   /   %d pts", mods.c_str(), result.score);
                std::snprintf(detail, sizeof(detail), "%.2f%%   /   %dx", result.accuracy / 100., result.combo);
                std::snprintf(status, sizeof(status), "%s", rankName(result.rank));
            }
            listRow(canvas, y, focused, title, detail, status);
        }
    }
}

}

void Renderer::progressionScreen(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& menu = app.menu;
    if (!top)
        C2D_DrawRectSolid(0, 0, 0, 320, 240, navy);
    if (top) {
        if (menu.page == Page::Stats)
            statsDetail(canvas, app);
        else if (menu.page == Page::Collection)
            collectionDetail(canvas, app);
        else
            recordsDetail(canvas, app);
        const char* status = app.progressionMessage ? app.progressionMessage :
                             app.profileInvalid ? "Profile unreadable. Changes are session only." :
                             app.profileSaveFailed ? "Profile changes could not be saved." : nullptr;
        if (status)
            canvas.text(status, 200, 221, 16, 374, alert, true);
        return;
    }

    if (menu.page != Page::Collection) {
        const char* statsLabels[] = {"Overview", "History", "Achievements"};
        const char* recordLabels[] = {"My scores", "Miis", "By mods", "Collections"};
        auto labels = menu.page == Page::Stats ? statsLabels : recordLabels;
        int count = menu.progressionTabs(), width = 320 / count;
        for (int index = 0; index < count; ++index) {
            int x = index * 320 / count + 2;
            bool active = menu.progressionTab == index;
            rounded(x, Menu::progressionTabTop, width - 4, Menu::progressionTabHeight, 6, active ? cyan : slate);
            canvas.text(labels[index], x + (width - 4) / 2, 20, 16, width - 9, active ? navy : white, true);
        }
    } else {
        rounded(Menu::progressionLeft, Menu::progressionTabTop, Menu::progressionWidth, Menu::progressionTabHeight, 6, dark);
        canvas.text("Manage collection", 160, 20, 18, 290, white, true);
    }

    progressionRows(canvas, app);
    footerButton(canvas, Menu::footerBack, Menu::footerBackWidth, "B", "Back");
    int first = menu.progressionFirst(), rows = menu.progressionCount;
    bool paged = rows > Menu::progressionPageSize;
    bool creating = menu.page == Page::Records && menu.progressionTab == Menu::Collections;
    if (paged) {
        pageButton(Menu::previousPage, -1, first > 0);
        pageButton(Menu::nextPage, 1, first + Menu::progressionPageSize < rows);
        char page[24];
        std::snprintf(page, sizeof(page), "%d / %d", first / Menu::progressionPageSize + 1,
                      (rows + Menu::progressionPageSize - 1) / Menu::progressionPageSize);
        canvas.text(page, 126, 220, 15, 42, lilac, true);
    }
    if (menu.page != Page::Collection && !(paged && creating)) {
        int center = paged ? 250 : creating ? 143 : 192;
        canvas.prompt({"L", "R"}, "Change tab", center, 220, 13, paged ? 128 : 144, lilac, true);
    }
    if (creating)
        footerButton(canvas, Menu::newLeft, Menu::newWidth, "Y", "New");
    if (menu.progressionConfirmation != Action::None) {
        C2D_DrawRectSolid(0, 0, 0, 320, 240, C2D_Color32(6, 8, 31, 213));
        rounded(8, 42, 304, 186, 9, navy);
        bool deleting = menu.progressionConfirmation == Action::DeleteCollection;
        int member = menu.progressionRow - menu.collectionActions();
        const char* name = deleting ? app.profile.collections()[menu.openedCollection].name.c_str() :
                           songPath(app.collectionSongs()[member]);
        canvas.text(deleting ? "Delete this collection?" : "Remove this song?", 160, 68, 23, 288, white, true);
        canvas.name(name, 160, 100, 18, 284, cyan, true);
        canvas.text(deleting ? "Its songs stay in the Library." : "The song stays in the Library.", 160, 125, 15, 284, lilac, true);
        canvas.confirmation(confirmationLayout::top, deleting ? "Delete" : "Remove", menu.progressionAccepting);
    }
}

}
