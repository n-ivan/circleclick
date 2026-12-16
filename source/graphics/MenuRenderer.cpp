#include "graphics/Renderer.hpp"
#include "core/Application.hpp"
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

void rounded(float left, float row, float width, float height, float radius, u32 color)
{
    C2D_DrawRectSolid(left + radius, row, 0, width - radius * 2, height, color);
    C2D_DrawRectSolid(left, row + radius, 0, width, height - radius * 2, color);
    for (float column : {left + radius, left + width - radius})
        for (float center : {row + radius, row + height - radius})
            C2D_DrawCircleSolid(column, center, 0, radius, color);
}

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

struct Canvas {
    C2D_TextBuf buffer;
    C2D_Font font;
    C2D_SpriteSheet art;
    Backgrounds& backgrounds;

    void text(const char* message, float column, float center, float height, float limit,
              u32 color = white, bool centered = false) const
    {
        C2D_Text parsed;
        if (font && std::all_of(message, message + std::strlen(message),
            [](unsigned char value) { return value >= 32 && value < 127; }))
            C2D_TextFontParse(&parsed, font, buffer, message);
        else
            C2D_TextParse(&parsed, buffer, message);
        float width, rows;
        C2D_TextGetDimensions(&parsed, 1, 1, &width, &rows);
        if (width <= 0 || rows <= 0)
            return;
        float factor = std::min(height / rows, limit / width);
        C2D_DrawText(&parsed, C2D_WithColor, column - (centered ? width * factor / 2 : 0),
                     center - rows * factor / 2, 0, factor, factor, color);
    }

    void scene(int index) const
    {
        if (art)
            C2D_DrawImageAt(C2D_SpriteSheetGetImage(art, index), 0, 0, 0);
        else
            text("CircleClick", 200, 122, 64, 365, pink, true);
    }
};

void skipIcon(float center, float row, float direction)
{
    C2D_DrawTriangle(center - direction * 6, row - 6, white, center - direction * 6, row + 6, white,
                     center + direction * 3, row, white, 0);
    C2D_DrawRectSolid(center + direction * 5 - 1, row - 6, 0, 2, 12, white);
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
        if (app.saveFailed)
            canvas.text("Settings not saved", 157, 18, 15, 180, white, true);
    }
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

void songInfo(const Canvas& canvas, const Application& app)
{
    const auto& menu = app.menu;
    const auto& map = app.songs[menu.selected()];
    auto image = canvas.backgrounds.get(map.background);
    if (image.tex)
        C2D_DrawImageAt(image, 0, 0, 0);
    else
        canvas.scene(1);
    u32 shade = C2D_Color32(6, 12, 43, 220);
    u32 edge = C2D_Color32(6, 12, 43, 40);
    C2D_DrawRectangle(0, 0, 0, 400, 240, shade, edge, shade, edge);
    char line[128];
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
    std::snprintf(line, sizeof(line), "%u plays%s", entry.plays, entry.best.noFail ? "   /   NF" : "");
    canvas.text(line, 316, 160, 15, 132, lilac, true);
    std::snprintf(line, sizeof(line), "CS %g     AR %g     OD %g     HP %g", map.size, map.approach, map.difficulty, map.drain);
    canvas.text(line, 16, 178, 18, 230);
    rounded(12, 197, 261, 31, 7, navy);
    std::snprintf(line, sizeof(line), "%d circles     %d sliders     %d spinners", map.circles, map.sliders, map.spinners);
    canvas.text(line, 22, 211, 16, 241);
    rounded(291, 197, 101, 31, 7, navy);
    canvas.text(app.controls.noFail ? "X  No Fail ON" : "X  No Fail OFF", 341, 211, 15, 92, cyan, true);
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
    bool active = card.group == app.menu.song;
    float left = card.left, top = card.top;
    float width = 314 - left;
    float height = LibraryCards::songHeight - 3;
    rounded(left, top, width, height, 6, active ? white : slate);
    auto image = canvas.backgrounds.get(map.background);
    if (!image.tex && canvas.art)
        image = C2D_SpriteSheetGetImage(canvas.art, 1);
    if (image.tex)
        banner(image, left + 10, top + 1, width - 12, height - 2);
    if (active)
        C2D_DrawTriangle(left + 3, top + 17, navy, left + 8, top + 21, navy, left + 3, top + 25, navy, 0);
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
    if (active && app.menuPlaying())
        bars(280, top + 27, white, app.menu.age);
}

void difficultyCard(const Canvas& canvas, const Application& app, LibraryCard card)
{
    const auto& group = app.menu.groups[card.group];
    const auto& map = app.songs[group.first + card.difficulty];
    const auto& best = app.profile.record(map.path).best;
    bool active = group.difficulty == card.difficulty;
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
    if (app.songs.empty()) {
        canvas.text("No songs yet", 160, 74, 30, 290, white, true);
        canvas.text("Copy beatmaps to /3ds/circleclick/Songs/", 160, 112, 15, 304, lilac, true);
        canvas.text("Restart after adding songs", 160, 138, 15, 304, lilac, true);
        button(35, 195, 250, 37, slate);
        canvas.text("<  Back", 160, 212, 21, 220, white, true);
        return;
    }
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
        C2D_DrawRectSolid(0, LibraryCards::bottom, 0, 320, 240 - LibraryCards::bottom, navy);
    }
    const char* sorts[] = {"Title", "Artist", "OD", "Recent"};
    const char* filters[] = {"All", "Faves", "Played", "Unplayed"};
    bool favourite = !menu.groups.empty() && app.profile.favourite(app.songs[menu.selected()].audio);
    const char* tools[] = {menu.query.empty() ? "Search" : menu.query.c_str(), sorts[int(menu.order)],
                           filters[int(menu.filter)], menu.groups.empty() ? "Reset" : favourite ? "Saved" : "+ Fav"};
    for (int index = 0; index < 4; ++index) {
        bool active = (index == 0 && !menu.query.empty()) || (index == 2 && menu.filter != Filter::All) ||
                      (index == 3 && favourite);
        button(index * 80 + 4, 3, 72, 25, active ? cyan : slate);
        canvas.text(tools[index], 40 + index * 80, 14, 15, 64, active ? navy : white, true);
    }
    if (menu.groups.empty()) {
        canvas.text("No matching songs", 160, 76, 24, 292, white, true);
        button(58, 105, 204, 43, pink);
        canvas.text("Clear filters", 160, 125, 22, 182, white, true);
        button(7, 195, 116, 37, slate);
        canvas.text("<  Back", 65, 212, 21, 104, white, true);
        return;
    }
    button(7, 195, 116, 37, slate);
    canvas.text("<  Back", 65, 212, 21, 104, white, true);
    button(132, 194, 181, 39, pink);
    playIcon(154, 214, 9);
    canvas.text("Play", 234, 211, 28, 118, white, true);
    if (app.loadFailed || app.saveFailed || (app.profileSaveFailed && menu.pulse)) {
        rounded(24, 63, 272, 44, 8, dark);
        canvas.text(app.loadFailed ? "Cannot read chart" : app.saveFailed ? "Settings not saved" : "Profile not saved",
                    160, 84, 21, 255, white, true);
    }
}

}

void Renderer::results(bool top)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const auto& chart = app.chart;
    const auto result = Result::from(chart);
    char line[128];
    if (top) {
        auto image = backgrounds.get(app.selected.background);
        if (image.tex)
            C2D_DrawImageAt(image, 0, 0, 0);
        else
            canvas.scene(1);
        C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(6, 9, 33, 168));
        canvas.text(app.selected.title.c_str(), 16, 25, 31, 260);
        canvas.text(app.selected.version.c_str(), 17, 53, 18, chart.bonus ? 145 : 238, lilac);
        if (chart.bonus) {
            std::snprintf(line, sizeof(line), "+%d spin", chart.bonus);
            canvas.text(line, 215, 53, 16, 90, cyan, true);
        }
        C2D_DrawCircleSolid(333, 72, 0, 52, chart.failed ? pink : cyan);
        C2D_DrawCircleSolid(333, 72, 0, 49, navy);
        canvas.text(rankName(result.rank), 333, 69, 77, 85, chart.failed ? pink : white, true);
        std::snprintf(line, sizeof(line), "%08d", result.score);
        canvas.text(line, 14, 93, 55, 245);
        std::snprintf(line, sizeof(line), "%.2f%%    /    %dx combo", result.accuracy / 100., result.combo);
        canvas.text(line, 16, 137, 23, 260, cyan);
        if (chart.noFail || chart.failed)
            canvas.text(chart.failed ? "FAILED" : "NO FAIL", 334, 138, 17, 100, white, true);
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
    const auto& best = app.previousBest;
    if (app.profileSaveFailed)
        canvas.text("Score not saved to SD", 160, 18, 21, 294, pink, true);
    else
        canvas.text(app.newRecord ? "NEW PERSONAL BEST" : chart.failed ? "TRY AGAIN" : "RESULTS",
                    160, 18, 21, 295, app.newRecord ? cyan : white, true);
    if (best.rank != Rank::Failed)
        std::snprintf(line, sizeof(line), "Previous best  %d   /   %+d pts", best.score, result.score - best.score);
    else
        std::snprintf(line, sizeof(line), "%s", chart.failed ? "No clear yet" : "First clear");
    canvas.text(line, 160, 43, 17, 292, lilac, true);
    rounded(10, 61, 300, 114, 10, dark);
    if (chart.timedHits) {
        std::snprintf(line, sizeof(line), "Mean  %+.1f ms", double(chart.offsetSum) / chart.timedHits);
        canvas.text(line, 160, 77, 17, 176, white, true);
        int peak = *std::max_element(chart.timing.begin(), chart.timing.end());
        for (int index = 0; index < int(chart.timing.size()); ++index) {
            float height = 51.f * chart.timing[index] / peak;
            float column = 25 + index * 13;
            C2D_DrawRectSolid(column, 144, 0, 10, 1, slate);
            if (height > 0)
                C2D_DrawRectSolid(column, 144 - height, 0, 10, height, index == 10 ? white : index < 10 ? cyan : pink);
        }
        canvas.text("Early", 23, 159, 15, 68, cyan);
        canvas.text("0 ms", 160, 159, 15, 80, white, true);
        canvas.text("Late", 267, 159, 15, 40, pink);
    } else {
        canvas.text("No timed hits", 160, 113, 20, 270, lilac, true);
    }
    button(10, 187, 145, 45, slate);
    button(165, 187, 145, 45, pink);
    canvas.text("B   Songs", 82, 207, 22, 124, white, true);
    canvas.text("A   Retry", 237, 207, 22, 124, white, true);
}

void Renderer::menuScreen(bool top, float eye)
{
    Canvas canvas{buffer, menuFont, art, backgrounds};
    const Menu& menu = app.menu;
    if (top && menu.page == Page::Library && !menu.groups.empty()) {
        songInfo(canvas, app);
    } else if (top) {
        if (menu.page == Page::Home && homeScene.ready())
            homeScene.draw(eye);
        else
            canvas.scene(0);
        C2D_DrawRectSolid(0, 211, 0, 400, 29, navy);
        const char* title = menu.page == Page::Stats ? "Lifetime stats" :
                            menu.page == Page::Settings ? "Settings" : "CircleClick";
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
        if (menu.page == Page::Home) {
            home(canvas, app);
        } else if (menu.page == Page::Library) {
            songList(canvas, app);
        } else if (menu.page == Page::Settings) {
            char mode[64], offset[64];
            std::snprintf(mode, sizeof(mode), "<     Controls: %s     >", modeName());
            std::snprintf(offset, sizeof(offset), "<     Offset: %+d ms     >", app.controls.offset);
            const char* labels[] = {mode, offset, app.controls.noFail ? "No Fail: ON" : "No Fail: OFF",
                                    app.controls.performance ? "Performance stats: ON" : "Performance stats: OFF", "<  Back"};
            for (int index = 0; index < Menu::settingsCount; ++index) {
                bool active = menu.focus == index;
                int row = Menu::settingsTop + Menu::settingsStep * index;
                button(16, row, 288, 36, active ? pink : slate, active);
                canvas.text(labels[index], 160, row + 17, 20, 262, white, true);
            }
            if (app.saveFailed)
                canvas.text("Settings not saved", 160, 231, 14, 256, cyan, true);
        } else {
            char counts[96];
            const auto& totals = app.profile.totals;
            auto minutes = static_cast<unsigned long long>(totals.milliseconds / 60000);
            std::snprintf(counts, sizeof(counts), "%u plays   /   %u clears", totals.plays, totals.clears);
            canvas.text(counts, 160, 24, 26, 295, cyan, true);
            std::snprintf(counts, sizeof(counts), "%.2f%% accuracy    /    %dx best", totals.accuracy(), totals.combo);
            canvas.text(counts, 160, 61, 21, 295, white, true);
            std::snprintf(counts, sizeof(counts), "%lluh %02llum %02us played", minutes / 60, minutes % 60,
                          unsigned(totals.milliseconds / 1000 % 60));
            canvas.text(counts, 160, 91, 19, 295, white, true);
            std::snprintf(counts, sizeof(counts), "%u songs   /   %u charts", unsigned(menu.groups.size()), unsigned(app.songs.size()));
            canvas.text(counts, 160, 127, 18, 295, lilac, true);
            std::snprintf(counts, sizeof(counts), "%d circles   /   %d sliders   /   %d spinners", menu.circles, menu.sliders, menu.spinners);
            canvas.text(counts, 160, 151, 16, 300, lilac, true);
            if (app.profileInvalid || app.profileSaveFailed)
                canvas.text("Profile unavailable - session only", 160, 174, 14, 294, pink, true);
            button(35, 185, 250, 40, pink);
            canvas.text("<  Back", 160, 203, 22, 200, white, true);
        }
    }
    if (top && app.controls.performance && stats[0]) {
        rounded(177, 3, 219, 17, 5, dark);
        canvas.text(stats, 287, 11, 13, 209, cyan, true);
    }
    if (menu.age < 10)
        C2D_DrawRectSolid(0, 0, 0, top ? 400 : 320, 240, C2D_Color32(9, 10, 30, 180 - menu.age * 18));
}

}
