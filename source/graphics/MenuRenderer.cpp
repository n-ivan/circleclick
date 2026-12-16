#include "graphics/Renderer.hpp"
#include "graphics/Canvas.hpp"
#include "core/Application.hpp"
#include "core/ModsMenu.hpp"
#include "input/Keys.hpp"
#include "gameplay/Mods.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace practice {
namespace {

const u32 navy = C2D_Color32(15, 17, 51, 255);
const u32 dark = C2D_Color32(6, 8, 31, 255);
const u32 slate = C2D_Color32(56, 59, 105, 255);
const u32 lilac = C2D_Color32(182, 187, 243, 255);
const u32 pink = C2D_Color32(248, 10, 100, 255);
const u32 cyan = C2D_Color32(23, 239, 246, 255);
const u32 white = C2D_Color32(255, 255, 255, 255);

void button(float left, float row, float width, float height, u32 color, bool focused = false)
{
    float curve = height * .25f;
    rounded(left + 2, row + 4, width, height, curve, dark);
    rounded(left, row, width, height, curve, focused ? white : C2D_Color32(108, 111, 162, 255));
    float inset = focused ? 2 : 1;
    rounded(left + inset, row + inset, width - 2 * inset, height - inset - (focused ? 2 : 0), curve - inset, color);
}

void playIcon(float left, float center, float size)
{
    C2D_DrawTriangle(left, center - size, white, left, center + size, white,
                     left + size * 1.6f, center, white, 0);
}

void bars(float left, float baseline, u32 color, int age)
{
    for (int index = 0; index < 5; ++index) {
        float height = 9 + 6 * std::sin(age * .115f + index * 1.2f);
        C2D_DrawRectSolid(left + index * 5, baseline - height, 0, 3, height, color);
    }
}

void skipIcon(float center, float row, float direction)
{
    C2D_DrawTriangle(center - direction * 6, row - 6, white, center - direction * 6, row + 6, white,
                     center + direction * 3, row, white, 0);
    C2D_DrawRectSolid(center + direction * 5 - 1, row - 6, 0, 2, 12, white);
}

void playerBadge(const Canvas& canvas, const Player& player)
{
    rounded(15, 4, 290, 28, 14, dark);
    canvas.text(player.guest ? "Guest" : "Mii", 27, 17, 15, 46, cyan);
    canvas.text(player.guest ? "Session only" : player.name.c_str(), 79, 17, 18, 141);
    canvas.text("Y  Switch", 229, 17, 16, 67, cyan);
}

void playerDialog(const Canvas& canvas, const Application& app)
{
    C2D_DrawRectSolid(0, 0, 0, 320, 240, C2D_Color32(4, 6, 22, 232));
    if (app.playerPanel == Application::PlayerPanel::Error) {
        canvas.text(app.playerError, 160, 110, 18, 299, white, true);
        canvas.text("A  OK", 160, 151, 17, 120, cyan, true);
        return;
    }
    canvas.text("Switch player", 160, 32, 29, 270, white, true);
    canvas.text("Guest progress only lasts for this session.", 160, 59, 15, 295, lilac, true);
    for (int i = 0; i < 2; ++i) {
        int y = 82 + 52 * i;
        button(24, y, 272, 42, i ? slate : pink, i == app.playerRow);
        canvas.text(i ? "Play as Guest" : "Choose a Mii", 160, y + 20, 21, 230, white, true);
    }
    canvas.text("B  Cancel", 160, 212, 17, 150, cyan, true);
}

void home(const Canvas& canvas, const Application& app)
{
    const Menu& menu = app.menu;
    if (!menu.groups.empty()) {
        float column = Menu::musicColumn;
        float center = Menu::musicRow;
        rounded(column - 69, center - 18, 138, 38, 18, dark);
        skipIcon(column - Menu::musicSpacing, center, -1);
        skipIcon(column + Menu::musicSpacing, center, 1);
        C2D_DrawCircleSolid(column, center, 0, 18, app.menuPlaying() ? cyan : lilac);
        C2D_DrawCircleSolid(column, center, 0, 16.5f, slate);
        if (app.controls.menuMusicPaused) {
            playIcon(column - 4, center, 7);
        } else {
            C2D_DrawRectSolid(column - 6, center - 6, 0, 4, 12, white);
            C2D_DrawRectSolid(column + 2, center - 6, 0, 4, 12, white);
        }
    }
    if (app.saveFailed)
        canvas.text("Settings not saved", 157, 18, 15, 180, white, true);
    else
        playerBadge(canvas, app.player);
    float lift = 2 + menu.focusPulse * .25f;
    float row = 42 - (menu.focus == 0 ? lift : 0);
    button(18, row, 284, 77, pink, menu.focus == 0);
    playIcon(82, row + 39, 17);
    canvas.text("Play", 125, row + 36, 62, 128);
    float settings = 138 - (menu.focus == 1 ? lift : 0);
    float stats = 138 - (menu.focus == 2 ? lift : 0);
    button(15, settings, 140, 49, slate, menu.focus == 1);
    button(165, stats, 140, 49, slate, menu.focus == 2);
    for (int index = 0; index < 8; ++index) {
        float angle = index * .785398f;
        C2D_DrawCircleSolid(36 + 9 * std::cos(angle), settings + 25 + 9 * std::sin(angle), 0, 2.6f, white);
    }
    C2D_DrawCircleSolid(36, settings + 25, 0, 9, white);
    C2D_DrawCircleSolid(36, settings + 25, 0, 4, slate);
    canvas.text("Settings", 54, settings + 23, 25, 92);
    for (int index = 0; index < 3; ++index)
        C2D_DrawRectSolid(186 + index * 8, stats + 25 - index * 6, 0, 6, 10 + index * 6, white);
    canvas.text("Stats", 218, stats + 23, 28, 74);
    if (menu.focus == 3)
        rounded(9, 201, 83, 32, 9, pink);
    C2D_DrawCircleSolid(27, 217, 0, 8, white);
    C2D_DrawCircleSolid(27, 217, 0, 5, menu.focus == 3 ? pink : navy);
    C2D_DrawRectSolid(25, 206, 0, 4, 10, white);
    canvas.text("Exit", 43, 216, 22, 48);
}

void songInfo(const Canvas& canvas, const Application& app, StereoView view)
{
    const auto& menu = app.menu;
    const auto& map = app.songs[menu.selected()];
    canvas.songBackground(map.background, view, true);
    u32 shade = C2D_Color32(6, 12, 43, 220);
    u32 edge = C2D_Color32(6, 12, 43, 40);
    C2D_DrawRectangle(0, 0, 0, 400, 240, shade, edge, shade, edge);
    char line[128];
    C2D_ViewTranslate(view.hudShift(), 0);
    canvas.text(map.title.c_str(), 15, 47, 52, 255);
    canvas.text(map.artist.c_str(), 16, 85, 30, 231, cyan);
    std::snprintf(line, sizeof(line), "Mapped by %.86s", map.creator.empty() ? "Unknown" : map.creator.c_str());
    canvas.text(line, 16, 111, 17, 225);
    rounded(15, 132, 116, 25, 12, pink);
    canvas.text(map.version.c_str(), 73, 143, 19, 99, white, true);
    const auto& entry = app.profile.record(map.path);
    rounded(242, 68, 149, 113, 9, navy);
    canvas.text("PERSONAL BEST", 316, 84, 14, 133, lilac, true);
    if (entry.best.rank != Rank::Failed) {
        std::snprintf(line, sizeof(line), "%s   %d", rankName(entry.best.rank), entry.best.score);
        canvas.text(line, 316, 109, 24, 136, cyan, true);
        std::snprintf(line, sizeof(line), "%.2f%%   /   %dx", entry.best.accuracy / 100., entry.best.combo);
        canvas.text(line, 316, 133, 16, 132, white, true);
    } else {
        canvas.text(entry.plays ? "No clear" : "Unplayed", 316, 118, 21, 132, white, true);
    }
    auto bestMods = modLabel(entry.best.mods);
    std::snprintf(line, sizeof(line), "%u play%s%s%s", entry.plays, entry.plays == 1 ? "" : "s", bestMods.empty() ? "" : "   /   ", bestMods.c_str());
    canvas.text(line, 316, 160, 15, 132, lilac, true);
    std::snprintf(line, sizeof(line), "CS %g     AR %g     OD %g     HP %g", map.size, map.approach, map.difficulty, map.drain);
    canvas.text(line, 16, 178, 18, 230);
    rounded(12, 197, 261, 31, 7, navy);
    std::snprintf(line, sizeof(line), "%d circle%s     %d slider%s     %d spinner%s",
                  map.circles, map.circles == 1 ? "" : "s",
                  map.sliders, map.sliders == 1 ? "" : "s",
                  map.spinners, map.spinners == 1 ? "" : "s");
    canvas.text(line, 22, 211, 16, 241);
    rounded(291, 197, 101, 31, 7, navy);
    auto mods = modLabel(app.controls.activeMods());
    canvas.text("X  Mods", 341, mods.empty() ? 211 : 205, 14, 91, cyan, true);
    if (!mods.empty())
        canvas.text(mods.c_str(), 341, 218, 13, 92, white, true);
    C2D_ViewReset();
}

u32 difficultyColor(float difficulty)
{
    if (difficulty < 3) return C2D_Color32(94, 210, 255, 255);
    if (difficulty < 5) return C2D_Color32(66, 236, 188, 255);
    if (difficulty < 6) return C2D_Color32(201, 244, 105, 255);
    if (difficulty < 7) return C2D_Color32(255, 190, 82, 255);
    if (difficulty < 8) return C2D_Color32(255, 105, 152, 255);
    return C2D_Color32(198, 142, 255, 255);
}

void banner(C2D_Image image, float left, float top, float width, float height)
{
    auto crop = *image.subtex;
    float fraction = height * crop.width / (width * crop.height);
    float inset = (crop.top - crop.bottom) * (1 - fraction) / 2;
    crop.top -= inset;
    crop.bottom += inset;
    crop.height = std::max(1, int(crop.height * fraction));
    image.subtex = &crop;
    C2D_DrawImageAt(image, left, top, 0, nullptr, width / crop.width, height / crop.height);
    u32 shade = C2D_Color32(5, 8, 30, 239);
    u32 edge = C2D_Color32(5, 8, 30, 65);
    C2D_DrawRectangle(left, top, 0, width, height, shade, edge, shade, edge);
}

void songCard(const Canvas& canvas, const Application& app, LibraryCard card)
{
    const auto& group = app.menu.groups[card.group];
    const auto& map = app.songs[group.first + group.difficulty];
    bool selected = card.group == app.menu.song;
    bool active = selected && !app.menu.onDifficulty;
    float left = card.left, top = card.top;
    float width = 314 - left;
    float height = LibraryCards::songHeight - 3;
    rounded(left, top, width, height, 6, active ? white : slate);
    auto image = canvas.backgrounds.get(map.background);
    if (!image.tex && canvas.art)
        image = C2D_SpriteSheetGetImage(canvas.art, 1);
    if (image.tex)
        banner(image, left + 10, top + 1, width - 12, height - 2);
    u32 arrow = active ? navy : white;
    if (card.group == app.menu.expanded)
        C2D_DrawTriangle(left + 1, top + 18, arrow, left + 9, top + 18, arrow, left + 5, top + 24, arrow, 0);
    else
        C2D_DrawTriangle(left + 3, top + 17, arrow, left + 8, top + 21, arrow, left + 3, top + 25, arrow, 0);
    float textLeft = left + 17;
    canvas.text(map.title.c_str(), textLeft, top + 11, 20, 226);
    canvas.text(map.artist.c_str(), textLeft, top + 29, 15, 151, lilac);
    int shown = std::min(10, group.count);
    for (int index = 0; index < shown; ++index) {
        float column = textLeft + 158 + index * 7;
        u32 color = difficultyColor(app.songs[group.first + index].difficulty);
        rounded(column, top + 24, 5, 10, 2, color);
    }
    if (group.count > shown)
        canvas.text("+", textLeft + 230, top + 28, 14, 9);
    if (selected && app.menuPlaying())
        bars(280, top + 27, white, app.menu.age);
}

void difficultyCard(const Canvas& canvas, const Application& app, LibraryCard card)
{
    const auto& group = app.menu.groups[card.group];
    const auto& map = app.songs[group.first + card.difficulty];
    const auto& best = app.profile.record(map.path).best;
    bool active = app.menu.onDifficulty && app.menu.song == card.group && group.difficulty == card.difficulty;
    float left = card.left, top = card.top;
    u32 color = difficultyColor(map.difficulty);
    rounded(left, top, 314 - left, 27, 6, color);
    rounded(left + 11, top + 1, 302 - left, 25, 5, navy);
    u32 tint = (color & 0x00ffffff) | (active ? 0x69000000 : 0x24000000);
    u32 fade = (color & 0x00ffffff) | (active ? 0x40000000 : 0x0c000000);
    C2D_DrawRectangle(left + 13, top + 1, 298 - left, 25, 0, tint, fade, tint, fade);
    C2D_DrawCircleSolid(left + 6, top + 13, 0, 3, navy);
    if (!active)
        C2D_DrawCircleSolid(left + 6, top + 13, 0, 1.8f, color);
    float available = 220 - left;
    canvas.text(map.version.c_str(), left + 17, top + 8, 15, available, white);
    canvas.text(map.creator.c_str(), left + 17, top + 20, 12, available, active ? white : lilac);
    rounded(240, top + 5, 68, 17, 8, active ? color : navy);
    if (best.rank != Rank::Failed) {
        char score[32];
        std::snprintf(score, sizeof(score), "%s  %d", rankName(best.rank), best.score);
        canvas.text(score, 274, top + 13, 14, 60, active ? navy : color, true);
    } else {
        char rating[20];
        std::snprintf(rating, sizeof(rating), "OD %g", map.difficulty);
        canvas.text(rating, 274, top + 13, 14, 54, active ? navy : color, true);
    }
}

void songList(const Canvas& canvas, const Application& app)
{
    const Menu& menu = app.menu;
    if (!menu.groups.empty()) {
        for (auto card : menu.cards()) {
            if (card.difficulty < 0)
                songCard(canvas, app, card);
            else
                difficultyCard(canvas, app, card);
        }
        int limit = menu.scrollLimit();
        if (limit > 0) {
            float span = LibraryCards::bottom - LibraryCards::top;
            float thumb = std::max(12.f, span * span / (limit + span));
            float position = (span - thumb) * menu.scrollPosition() / limit;
            C2D_DrawRectSolid(317, LibraryCards::top + position, 0, 2, thumb, lilac);
        }
        C2D_DrawRectSolid(0, 0, 0, 320, LibraryCards::top, navy);
    }
    button(4, 3, LibraryCards::backWidth - 8, 25, slate);
    C2D_DrawCircleSolid(18, 15, 0, 9, white);
    canvas.text("B", 18, 14, 16, 12, navy, true);
    C2D_DrawLine(33, 15, white, 48, 15, white, 2, 0);
    for (int side : {-1, 1})
        C2D_DrawLine(33, 15, white, 39, 15 + side * 6, white, 2, 0);
    bool mods = app.controls.activeMods() != 0;
    constexpr int modsWidth = ModsMenu::libraryRight - LibraryCards::backWidth;
    button(LibraryCards::backWidth + 2, 3, modsWidth - 4, 25, mods ? cyan : slate);
    canvas.text("X Mods", LibraryCards::backWidth + modsWidth / 2, 14, 15, modsWidth - 9, mods ? navy : white, true);
    const char* filters[] = {"All", "Faves", "Played", "Unplayed"};
    auto tool = [&](int left, int right, const char* label, bool active) {
        button(left + 4, 3, right - left - 8, 25, active ? cyan : slate);
        canvas.text(label, (left + right) / 2, 14, 15, right - left - 16, active ? navy : white, true);
    };
    tool(240, 320, "Y  Records", false);
    if (app.songs.empty()) {
        canvas.text("No songs yet", 160, 74, 30, 290, white, true);
        canvas.text("Copy beatmaps to /3ds/circleclick/Songs/", 160, 112, 15, 304, lilac, true);
        canvas.text("Restart after adding songs", 160, 138, 15, 304, lilac, true);
        return;
    }
    const char* filter = filters[int(menu.filter)];
    char collection[64];
    if (!menu.collectionFilter.empty()) {
        std::snprintf(collection, sizeof(collection), "%s%s%s", menu.collectionFilter.c_str(),
                      menu.filter == Filter::All ? "" : " / ", menu.filter == Filter::All ? "" : filter);
        filter = collection;
    }
    tool(ModsMenu::libraryRight, 160, menu.query.empty() ? "Search" : menu.query.c_str(), !menu.query.empty());
    tool(160, 240, filter, menu.filter != Filter::All || !menu.collectionFilter.empty());
    if (menu.groups.empty()) {
        canvas.text("No matching songs", 160, 76, 24, 292, white, true);
        button(58, 105, 204, 43, pink);
        canvas.text("Clear filters", 160, 125, 22, 182, white, true);
        return;
    }
    if (app.loading) {
        rounded(80, 103, 160, 36, 9, dark);
        canvas.text("Loading...", 160, 120, 22, 145, white, true);
    }
    if (app.loadFailed || app.saveFailed || (app.profileSaveFailed && menu.pulse)) {
        rounded(24, 63, 272, 44, 8, dark);
        canvas.text(app.loadFailed ? "Cannot read chart" : app.saveFailed ? "Settings not saved" : "Profile not saved",
                    160, 84, 21, 255, white, true);
    }
}

void pauseInfo(const Canvas& canvas, const Application& app, StereoView view)
{
    canvas.songBackground(app.selected.background, view);
    C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(6, 9, 33, 183));
    canvas.text("PAUSED", 200 + view.letterShift(), 49, 51, 280, white, true);
    canvas.text(app.selected.title.c_str(), 200, 91, 26, 370, white, true);
    canvas.text(app.selected.version.c_str(), 200, 116, 19, 352, cyan, true);
    const auto& chart = app.chart;
    char line[48];
    rounded(14, 138, 372, 61, 12, navy);
    auto metric = [&](float x, const char* label, int width) {
        canvas.text(label, x, 153, 14, width, lilac, true);
        canvas.text(line, x, 179, 23, width, white, true);
    };
    std::snprintf(line, sizeof(line), "%08d", chart.score());
    metric(90, "SCORE", 142);
    std::snprintf(line, sizeof(line), "%dx", chart.combo);
    metric(213, "COMBO", 88);
    std::snprintf(line, sizeof(line), "%.2f%%", chart.accuracy());
    metric(319, "ACCURACY", 116);
    float progress = std::clamp(float(chart.time) / std::max(1, chart.end), 0.f, 1.f);
    rounded(17, 215, 308, 8, 4, slate);
    C2D_DrawRectSolid(21, 217, 0, 300 * progress, 4, cyan);
    C2D_DrawCircleSolid(21 + 300 * progress, 219, 0, 5, white);
    std::snprintf(line, sizeof(line), "%.0f%%", progress * 100);
    canvas.text(line, 360, 218, 17, 55, white, true);
}

void pauseButtons(const Canvas& canvas, const Application& app)
{
    const char* labels[] = {"Resume", "Restart", "Settings", "Song select"};
    for (int i = 0; i < Menu::pauseCount; ++i) {
        bool active = app.menu.focus == i;
        int row = Menu::pauseTop + i * Menu::pauseStep;
        button(16, row, 288, Menu::pauseHeight, active ? pink : slate, active);
        canvas.text(labels[i], 160, row + 19, 23, 244, white, true);
    }
    char line[80];
    canvas.text("START or B to resume", 160, 207, 16, 300, white, true);
    std::snprintf(line, sizeof(line), "L / R  %+d ms", app.controls.offset);
    if (app.controls.mode != Mode::Touch)
        std::snprintf(line, sizeof(line), "L / R  %+d ms     X / Y  Bind %s / %s", app.controls.offset,
                      keys[app.controls.buttons[0]].name, keys[app.controls.buttons[1]].name);
    canvas.text(app.saveFailed ? "Settings not saved" : line, 160, 227, 15, 303, cyan, true);
}

}

void Renderer::countdown(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    float x = top ? 200 : 160;
    char digit[] = {char('0' + app.menu.countdown()), 0};
    C2D_DrawCircleSolid(x, 120, 0, 36, C2D_Color32(6, 9, 33, 185));
    canvas.text(digit, x, 118, 56, 60, white, true);
}

void Renderer::results(StereoView view)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& chart = app.chart;
    const auto result = Result::from(chart);
    char line[128];
    if (view.top) {
        canvas.songBackground(app.selected.background, view);
        C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(6, 9, 33, 168));
        canvas.text(app.selected.title.c_str(), 16, 25, 31, 260);
        canvas.text(app.selected.version.c_str(), 17, 53, 18, chart.bonus ? 145 : 238, lilac);
        if (chart.bonus) {
            std::snprintf(line, sizeof(line), "+%d spin", chart.bonus);
            canvas.text(line, 215, 53, 16, 90, cyan, true);
        }
        float badge = 333 + view.badgeShift();
        C2D_DrawCircleSolid(badge, 72, 0, 52, chart.failed ? pink : cyan);
        C2D_DrawCircleSolid(badge, 72, 0, 49, navy);
        canvas.text(rankName(result.rank), 333 + view.letterShift(), 69, 77, 85, chart.failed ? pink : white, true);
        std::snprintf(line, sizeof(line), "%08d", result.score);
        canvas.text(line, 14 + view.hudShift(), 93, 55, 245);
        std::snprintf(line, sizeof(line), "%.2f%%    /    %dx combo", result.accuracy / 100., result.combo);
        canvas.text(line, 16, 137, 23, 260, cyan);
        auto mods = modLabel(result.mods);
        if (chart.failed && mods.empty())
            mods = "FAILED";
        canvas.text(mods.c_str(), 334, 138, 17, 110, white, true);
        const char* names[] = {"300", "100", "50", "MISS"};
        int values[] = {chart.perfect, chart.good, chart.partial, chart.misses()};
        for (int index = 0; index < 4; ++index) {
            float center = 56 + index * 96;
            rounded(center - 45, 162, 90, 68, 9, navy);
            canvas.text(names[index], center, 179, 16, 80, index == 3 ? pink : lilac, true);
            std::snprintf(line, sizeof(line), "%d", values[index]);
            canvas.text(line, center, 207, 29, 78, white, true);
        }
        return;
    }
    C2D_DrawRectSolid(0, 0, 0, 320, 240, navy);
    const auto& best = app.comparison;
    auto mods = modLabel(result.mods);
    const char* mode = mods.empty() ? "NM" : mods.c_str();
    if (result.mods & Mod::Autoplay) {
        canvas.text("AUTOPLAY", 160, 18, 21, 294, lilac, true);
        canvas.text("Scores and stats are disabled", 160, 49, 17, 292, lilac, true);
    } else if (best.tracked) {
        const char* title = app.profileSaveFailed ? "Score not saved to SD" :
                            best.newOverall ? "NEW PERSONAL BEST" : best.newSameMods ? "NEW MOD RECORD" :
                            chart.failed ? "TRY AGAIN" : "RESULTS";
        canvas.text(title, 160, 18, 21, 294, app.profileSaveFailed ? pink :
                    best.newOverall || best.newSameMods ? cyan : white, true);
        auto compare = [&](const Result& previous, const char* name, int y) {
            if (previous.rank != Rank::Failed)
                std::snprintf(line, sizeof(line), "%s  %d   /   %+d pts", name, previous.score, result.score - previous.score);
            else
                std::snprintf(line, sizeof(line), "%s  /  %s", name, chart.failed ? "No clear yet" : "First clear");
            canvas.text(line, 160, y, 15, 292, lilac, true);
        };
        compare(best.overall, "Previous overall best", 39);
        char label[64];
        std::snprintf(label, sizeof(label), "Previous %s best", mode);
        compare(best.sameMods, label, 61);
    } else {
        canvas.text(chart.failed ? "TRY AGAIN" : "RESULTS", 160, 18, 21, 294, white, true);
    }
    rounded(10, 77, 300, 100, 10, dark);
    if (chart.timedHits) {
        std::snprintf(line, sizeof(line), "Mean  %+.1f ms", double(chart.offsetSum) / chart.timedHits);
        canvas.text(line, 160, 91, 16, 176, white, true);
        int peak = *std::max_element(chart.timing.begin(), chart.timing.end());
        for (int index = 0; index < int(chart.timing.size()); ++index) {
            float height = 41.f * chart.timing[index] / peak;
            float column = 25 + index * 13;
            C2D_DrawRectSolid(column, 144, 0, 10, 1, slate);
            if (height > 0)
                C2D_DrawRectSolid(column, 144 - height, 0, 10, height, index == 10 ? white : index < 10 ? cyan : pink);
        }
        canvas.text("Early", 23, 159, 15, 68, cyan);
        canvas.text("0 ms", 160, 159, 15, 80, white, true);
        canvas.text("Late", 267, 159, 15, 40, pink);
    } else {
        canvas.text("No timed hits", 160, 126, 20, 270, lilac, true);
    }
    button(10, 187, 145, 45, slate);
    button(165, 187, 145, 45, pink);
    canvas.text("B   Songs", 82, 207, 22, 124, white, true);
    canvas.text("A   Retry", 237, 207, 22, 124, white, true);
}

void Renderer::menuScreen(bool top, float eye)
{
    if (top && (app.menu.page == Page::Mods || app.menu.progression())) {
        if (homeScene.ready())
            homeScene.draw(eye, false);
        C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(8, 11, 41, 185));
    }
    if (app.menu.page == Page::Mods) {
        modsScreen(top);
        return;
    }
    if (app.menu.page == Page::Storage) {
        if (!top && app.imports.active()) {
            C2D_DrawRectSolid(0, 0, 0, 320, 240, navy);
            app.imports.draw(Canvas{buffer, menuFont, art, backgrounds});
        } else {
            storageScreen(top);
        }
        return;
    }
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const Menu& menu = app.menu;
    if (menu.progression()) {
        progressionScreen(top);
    } else if (top && menu.paused()) {
        pauseInfo(canvas, app, {true, eye});
    } else if (top && menu.page == Page::Library && !menu.groups.empty()) {
        songInfo(canvas, app, {true, eye});
    } else if (top) {
        if (homeScene.ready())
            homeScene.draw(eye);
        else
            canvas.scene(0);
        C2D_DrawRectSolid(0, 211, 0, 400, 29, navy);
        const char* title = menu.page == Page::Settings ? "Settings" : "CircleClick";
        char line[256];
        if (menu.page == Page::Home && !menu.groups.empty()) {
            const auto& map = app.songs[menu.selected()];
            std::snprintf(line, sizeof(line), "%.110s    /    %.110s", map.artist.c_str(), map.title.c_str());
            title = line;
        }
        canvas.text(title, 13, 224, 19, 334);
        if (app.menuPlaying())
            bars(362, 233, cyan, menu.age);
    } else {
        C2D_DrawRectSolid(0, 0, 0, 320, 240, navy);
        C2D_DrawCircleSolid(248, 112, 0, 131, C2D_Color32(31, 34, 80, 255));
        C2D_DrawCircleSolid(248, 112, 0, 108, navy);
        for (int row = 0; row < 9; ++row)
            for (int column = 0; column < 16 - row; ++column)
                C2D_DrawCircleSolid(5 + 10 * column, 5 + 10 * row, 0, 2.7f - row * .23f, slate);
        if (menu.page == Page::Pause) {
            pauseButtons(canvas, app);
        } else if (menu.page == Page::Home) {
            home(canvas, app);
        } else if (menu.page == Page::Library) {
            songList(canvas, app);
        } else if (menu.page == Page::Settings) {
            settings();
        }
    }
    if (!top && app.playerPanel != Application::PlayerPanel::Closed)
        playerDialog(canvas, app);
    if (!top && app.binding >= 0) {
        char line[64];
        C2D_DrawRectSolid(0, 0, 0, 320, 240, C2D_Color32(6, 9, 33, 190));
        rounded(10, 56, 300, 128, 12, navy);
        std::snprintf(line, sizeof(line), "Bind hit %d", app.binding + 1);
        canvas.text(line, 160, 84, 22, 278, white, true);
        canvas.text("Flick the Circle Pad or press a button", 160, 112, 17, 280, cyan, true);
        canvas.text("L / R / D-pad / A / B / X / Y", 160, 135, 15, 280, white, true);
        canvas.text("Choose an unused input or START to cancel", 160, 161, 15, 276, lilac, true);
    }
    if (top && app.controls.performance && stats[0]) {
        rounded(135, 3, 261, 17, 5, dark);
        canvas.text(stats, 265, 11, 13, 251, cyan, true);
    }
    if (menu.age < 10)
        C2D_DrawRectSolid(0, 0, 0, top ? 400 : 320, 240, C2D_Color32(9, 10, 30, 180 - menu.age * 18));
}

}
