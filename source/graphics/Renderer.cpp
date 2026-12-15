#include "graphics/Renderer.hpp"
#include "core/Application.hpp"
#include "input/Keys.hpp"
#include <cmath>
#include <cstdio>

namespace practice {

namespace {
const u32 ink = C2D_Color32(12, 17, 33, 255);
const u32 panel = C2D_Color32(21, 30, 51, 255);
const u32 grid = C2D_Color32(37, 51, 76, 255);
const u32 mint = C2D_Color32(77, 246, 200, 255);
const u32 coral = C2D_Color32(255, 104, 116, 255);
const u32 white = C2D_Color32(240, 246, 255, 255);
}

Renderer::Renderer(const Application& application)
    : app(application), buffer(C2D_TextBufNew(512)), start(svcGetSystemTick())
{
}

Renderer::~Renderer()
{
    if (buffer)
        C2D_TextBufDelete(buffer);
}

void Renderer::draw(C3D_RenderTarget* top, C3D_RenderTarget* bottom)
{
    if (++frames == 30) {
        u64 now = svcGetSystemTick();
        double elapsed = double(now - start) / SYSCLOCK_ARM11;
        std::snprintf(stats, sizeof(stats), "%.1f fps   %.2f ms   %lu KiB linear free",
                      frames / elapsed, elapsed * 1000 / frames, static_cast<unsigned long>(linearSpaceFree() / 1024));
        frames = 0;
        start = now;
    }
    C2D_TextBufClear(buffer);
    C2D_TargetClear(top, ink);
    C2D_TargetClear(bottom, ink);
    C2D_SceneBegin(top);
    topScreen();
    C2D_SceneBegin(bottom);
    tablet();
    if (app.rhythm && !app.audio.available() && !app.chart.finished())
        label(160, 190, "Silent mode: DSP unavailable", coral, .4f);
}

void Renderer::label(float center, float row, const char* message, u32 color, float size)
{
    C2D_Text text;
    C2D_TextParse(&text, buffer, message);
    C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, center, row, 0, size, size, color);
}

void Renderer::cursor(bool top)
{
    Point position = screen(app.game.cursor, top);
    float outer = 6.f + app.flash * .45f;
    C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, outer + 1, ink);
    C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, outer, app.flash ? (app.feedback == Result::Hit ? mint : coral) : white);
    C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, outer - 2, ink);
    C2D_DrawCircleSolid(position.horizontal, position.vertical, 0, 1.5f, white);
}

void Renderer::approachRing(Point center, float size, u32 color)
{
    static Point unit[33];
    if (!unit[0].horizontal) {
        for (int index = 0; index <= 32; ++index) {
            float angle = index * (6.2831853f / 32);
            unit[index] = {std::cos(angle), std::sin(angle)};
        }
    }
    for (int index = 0; index < 32; ++index)
        C2D_DrawLine(center.horizontal + size * unit[index].horizontal,
                     center.vertical + size * unit[index].vertical, color,
                     center.horizontal + size * unit[index + 1].horizontal,
                     center.vertical + size * unit[index + 1].vertical, color, 1.5f, 0);
}

void Renderer::sliderBody(const Slider& path, int index, bool top, u32 color, float size)
{
    Point origin = app.chart.target(index);
    auto position = [&](float fraction) { return screen(path.at(origin, fraction), top); };
    int elapsed = app.chart.time - app.chart.noteTime(index);
    int span = std::clamp(int(std::max(0, elapsed) / path.spanTime), 0, path.spans - 1);
    size_t stride = (path.path.size() + 31) / 32;
    for (int pass = 0; pass < 2; ++pass) {
        u32 shade = pass ? panel : color;
        float width = pass ? size - 2 : size;
        Point previous = screen(origin, top);
        C2D_DrawCircleSolid(previous.horizontal, previous.vertical, 0, width, shade);
        for (size_t sample = 0; sample + 1 < path.path.size(); sample += stride) {
            auto offset = path.path[std::min(sample + stride, path.path.size() - 1)];
            Point point = screen({origin.horizontal + offset.horizontal, origin.vertical + offset.vertical}, top);
            if (distanceSquared(previous, point) > .01f)
                C2D_DrawLine(previous.horizontal, previous.vertical, shade, point.horizontal, point.vertical,
                             shade, 2 * width, 0);
            C2D_DrawCircleSolid(point.horizontal, point.vertical, 0, width, shade);
            previous = point;
        }
    }
    auto event = std::lower_bound(path.events.begin(), path.events.end(), elapsed,
                                  [](const SliderEvent& item, int time) { return item.elapsed < time; });
    int limit = int(std::round((span + 1) * path.spanTime));
    for (int shown = 0; event != path.events.end() && event->elapsed < limit && shown < 32; ++event, ++shown) {
        Point tick = position(event->progress);
        C2D_DrawCircleSolid(tick.horizontal, tick.vertical, 0, 2, white);
    }
    float end = span % 2 ? 0.f : 1.f;
    Point tip = position(end);
    if (span + 1 < path.spans) {
        Point back = position(end ? .94f : .06f);
        float factor = size * .48f / std::max(.01f, std::sqrt(distanceSquared(tip, back)));
        float horizontal = (back.horizontal - tip.horizontal) * factor;
        float vertical = (back.vertical - tip.vertical) * factor;
        for (int side : {-1, 1})
            C2D_DrawLine(tip.horizontal + horizontal, tip.vertical + vertical, white,
                         tip.horizontal - horizontal + side * vertical,
                         tip.vertical - vertical - side * horizontal, white, 3, 0);
    } else {
        C2D_DrawCircleSolid(tip.horizontal, tip.vertical, 0, size * .42f, color);
    }
    if (app.chart.tracking.index == index || elapsed >= 0) {
        Point ball = position(path.progress(elapsed));
        bool following = app.chart.tracking.index == index && app.chart.tracking.following;
        approachRing(ball, size * 2.4f, following ? mint : coral);
        C2D_DrawCircleSolid(ball.horizontal, ball.vertical, 0, size * .8f, white);
        C2D_DrawCircleSolid(ball.horizontal, ball.vertical, 0, size * .6f, color);
    }
}

void Renderer::spinner(bool top, int remaining, int duration)
{
    Point center = screen(Spinner::center, top);
    const auto& spin = app.chart.spinner;
    if (remaining > 0) {
        approachRing(center, 64 + 36.f * remaining / app.chart.rules.preempt, mint);
        label(center.horizontal, 109, "SPIN", white, .65f);
        return;
    }
    bool clear = spin.turns >= spin.required;
    u32 color = clear ? mint : spin.tracking ? white : coral;
    approachRing(center, 73, grid);
    approachRing(center, 58, grid);
    C2D_DrawCircleSolid(center.horizontal, center.vertical, 0, 46, ink);
    float progress = spin.progress();
    for (int index = 0; index < 48 * progress; ++index) {
        float angle = index * (6.2831853f / 48);
        C2D_DrawCircleSolid(center.horizontal + 66 * std::sin(angle),
                            center.vertical - 66 * std::cos(angle), 0, 4, color);
    }
    char text[48];
    std::snprintf(text, sizeof(text), "%d / %d", spin.turns, spin.required);
    label(center.horizontal, 98, text, white, .56f);
    if (spin.bonus())
        std::snprintf(text, sizeof(text), "+%d", spin.bonus());
    else
        std::snprintf(text, sizeof(text), "%s", clear ? "CLEAR" : "SPIN");
    label(center.horizontal, 122, text, color, .48f);
    float left = center.horizontal - 80;
    C2D_DrawRectSolid(left, 31, 0, 160, 3, grid);
    C2D_DrawRectSolid(left, 31, 0, 160.f * (duration + remaining) / duration, 3, white);
    label(center.horizontal, 199, app.controls.mode == Mode::Touch ?
          "Trace circles with the stylus" : "Hold a hit button and spin", mint, .44f);
}

void Renderer::notes(bool top)
{
    for (int index = std::min(app.chart.next + 15, app.chart.count - 1); index >= app.chart.next; --index) {
        int remaining = app.chart.noteTime(index) - app.chart.time;
        if (remaining > app.chart.rules.preempt)
            continue;
        Point center = screen(app.chart.target(index), top);
        u32 color = index == app.chart.next ? mint : C2D_Color32(109, 139, 190, 255);
        int number = 1 + index % 4;
        if (app.mapped()) {
            const Note& note = app.selected.notes[index];
            if (note.spinDuration) {
                if (index == app.chart.next)
                    spinner(top, remaining, note.spinDuration);
                continue;
            }
            Color combo = app.selected.color(note.color);
            color = C2D_Color32(combo.red, combo.green, combo.blue, 255);
            number = note.number;
        }
        float size = app.chart.rules.hitRadius * scale;
        if (auto slider = app.chart.slider(index)) {
            sliderBody(*slider, index, top, color, size);
            if (app.chart.tracking.index == index)
                continue;
        }
        float progress = float(std::max(0, remaining)) / app.chart.rules.preempt;
        float ring = size + (app.mapped() ? size * 3 : 25.f) * progress;
        if (remaining > 0)
            approachRing(center, ring, color);
        if (app.mapped() && index == app.chart.next)
            C2D_DrawCircleSolid(center.horizontal, center.vertical, 0, size + 1, white);
        C2D_DrawCircleSolid(center.horizontal, center.vertical, 0, size, color);
        C2D_DrawCircleSolid(center.horizontal, center.vertical, 0, size - 2, ink);
        char digits[12];
        int digitCount = std::snprintf(digits, sizeof(digits), "%d", number);
        float font = std::min(.62f, size / (12.f * digitCount));
        label(center.horizontal, center.vertical - 16 * font, digits, white, font);
    }
    float middle = top ? 200 : 160;
    if (!app.mapped() && app.chart.time < 1000)
        label(middle, 105, "Get ready   /   120 BPM", white, .6f);
    for (const auto& judgment : app.chart.recent) {
        int age = app.chart.time - judgment.time;
        if (judgment.grade == Grade::None || age >= 320)
            continue;
        const char* grades[] = {"", "300", "100", "50", "MISS"};
        Point point = screen(judgment.point, top);
        float row = std::clamp(point.vertical - 24 - age * .04f, 2.f, 218.f);
        float center = std::clamp(point.horizontal, middle - 134, middle + 134);
        label(center, row, grades[static_cast<int>(judgment.grade)], judgment.grade == Grade::Miss ? coral : mint);
    }
    if (app.debug && app.chart.next > app.chart.misses()) {
        char timing[48];
        std::snprintf(timing, sizeof(timing), "%+d ms  %s", app.chart.lastOffset,
                      app.chart.lastOffset < 0 ? "early" : app.chart.lastOffset > 0 ? "late" : "on time");
        label(middle, 219, timing, white, .42f);
    }
    C2D_DrawRectSolid(middle - 160, 0, 0, 320.f * app.chart.time / app.chart.end, 2, mint);
    if (app.mapped()) {
        C2D_DrawRectSolid(middle - 160, 4, 0, 320, 4, grid);
        C2D_DrawRectSolid(middle - 160, 4, 0, 3.2f * app.chart.health, 4,
                          app.chart.health <= 25 ? coral : mint);
    }
}

void Renderer::playfield(bool top)
{
    if (app.rhythm) {
        notes(top);
        cursor(top);
        return;
    }
    Point target = screen(app.game.target, top);
    C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, radius * scale, mint);
    C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, radius * scale - 2, panel);
    C2D_DrawCircleSolid(target.horizontal, target.vertical, 0, 5, mint);
    cursor(top);
}

const char* Renderer::modeName() const
{
    if (app.controls.mode == Mode::Touch)
        return "Touch";
    return app.controls.mode == Mode::Tablet ? "Tablet" : "Hybrid";
}

void Renderer::playbackInfo(float middle)
{
    char message[96];
    int elapsed = app.music.clock.elapsed;
    std::snprintf(message, sizeof(message), "%s   %02d:%02d.%03d   %u Hz   Gaps: %u",
                  app.music.ogg ? "Ogg" : "MP3", elapsed / 60000, elapsed / 1000 % 60, elapsed % 1000,
                  app.music.clock.rate, app.music.clock.underruns);
    label(middle, 61, app.music.clock.rate ? message : "Buffering...", mint, .42f);
    int adjusted = std::max(0, elapsed - app.controls.offset);
    C2D_DrawRectSolid(middle - 120, 82, 0, 240, 2, grid);
    C2D_DrawRectSolid(middle - 120 + (adjusted % 1000) * .24f, 79, 0, 3, 8, white);
}

void Renderer::library()
{
    if (app.songs.empty()) {
        label(200, 88, "No playable charts found", coral);
        label(200, 125, "/3ds/circleclick/Songs/", white);
        return;
    }
    const auto& map = app.songs[app.selection];
    char line[128];
    std::snprintf(line, sizeof(line), "SONGS     %u / %u", unsigned(app.selection + 1), unsigned(app.songs.size()));
    label(200, 16, line, mint);
    label(200, 54, map.title.substr(0, 32).c_str(), white, .61f);
    label(200, 84, map.artist.substr(0, 40).c_str(), white);
    label(200, 118, map.version.substr(0, 34).c_str(), mint, .56f);
    std::snprintf(line, sizeof(line), "%d circles   %d sliders   CS %.1f   AR %.1f   OD %.1f",
                  map.circles, map.sliders, map.size, map.approach, map.difficulty);
    label(200, 157, line, white, .43f);
    std::snprintf(line, sizeof(line), "%d spinners    HP %.1f", map.spinners, map.drain);
    label(200, 191, line, white);
}

void Renderer::topScreen()
{
    C2D_DrawRectSolid(40, 0, 0, 320, 240, panel);
    if (app.browsing) {
        library();
        return;
    }
    if (app.streaming && !app.game.paused && (app.music.error() || (!app.rhythm && app.music.finished))) {
        label(200, 48, app.music.error() ? "Playback unavailable" : "Track complete", mint, .65f);
        if (app.music.error())
            label(200, 96, !app.audio.available() ? "DSP unavailable" :
                  app.mapped() ? "Check the beatmap audio file" :
                  app.music.ogg ? "Check /3ds/circleclick/music.ogg" : "Check /3ds/circleclick/music.mp3", white);
        else {
            char summary[80];
            std::snprintf(summary, sizeof(summary), "%.2f seconds   /   %u gaps",
                          app.music.clock.elapsed / 1000.0, app.music.clock.underruns);
            label(200, 96, summary, white);
        }
        label(200, 156, app.mapped() ? "A   Retry     B   Songs" : "A   Retry     B   Rhythm chart", mint);
        return;
    }
    if (app.rhythm && app.chart.finished()) {
        char line[96];
        label(200, 15, app.chart.failed ? "FAILED" : "RESULTS", app.chart.failed ? coral : mint, .8f);
        std::snprintf(line, sizeof(line), "%d points   /   %.2f%%", app.chart.score(), app.chart.accuracy());
        label(200, 65, line, white, .65f);
        std::snprintf(line, sizeof(line), "300: %d    100: %d    50: %d", app.chart.perfect, app.chart.good, app.chart.partial);
        label(200, 110, line, white);
        std::snprintf(line, sizeof(line), "Miss: %d    Best combo: %dx", app.chart.misses(), app.chart.best);
        label(200, 142, line, white);
        if (app.chart.bonus) {
            std::snprintf(line, sizeof(line), "Spinner bonus: +%d", app.chart.bonus);
            label(200, 167, line, mint, .4f);
        }
        label(200, 194, app.mapped() ? "A   Retry      B   Songs" : "A   Retry      B   Exit", mint);
        return;
    }
    if (!app.game.paused && app.controls.mode != Mode::Tablet) {
        char summary[80];
        label(200, 26, modeName(), mint, .8f);
        if (app.streaming && !app.rhythm)
            playbackInfo(200);
        if (app.rhythm)
            std::snprintf(summary, sizeof(summary), "%dx    /    %.1f%%", app.chart.combo, app.chart.accuracy());
        else
            std::snprintf(summary, sizeof(summary), "%u hits     /     %u misses", app.game.hits, app.game.misses);
        label(200, 87, summary, white, .75f);
        if (app.controls.mode == Mode::Touch)
            label(200, 140, "Tap a target to hit", mint);
        else {
            std::snprintf(summary, sizeof(summary), "Aim and press %s or %s",
                          keys[app.controls.buttons[0]].name, keys[app.controls.buttons[1]].name);
            label(200, 140, summary, mint);
        }
        label(200, 205, app.debug ? stats : "START   Pause      SELECT   Stats", white, .4f);
        return;
    }
    char count[32];
    label(20, 94, app.rhythm ? "RUN" : "HIT", mint, .38f);
    if (app.rhythm)
        std::snprintf(count, sizeof(count), "%dx", app.chart.combo);
    else
        std::snprintf(count, sizeof(count), "%u", app.game.hits);
    label(20, 111, count, white);
    label(380, 94, app.rhythm ? "ACC" : "MISS", coral, .38f);
    if (app.rhythm)
        std::snprintf(count, sizeof(count), "%.0f%%", app.chart.accuracy());
    else
        std::snprintf(count, sizeof(count), "%u", app.game.misses);
    label(380, 111, count, white);
    if (app.game.paused) {
        label(200, 12, "PAUSED", mint, .7f);
        label(200, 57, "START   Resume     /     A   Restart", white);
        label(200, 84, "B   Exit to launcher", white);
        label(200, 116, app.rhythm ? "SELECT   Free practice" : "SELECT   Rhythm chart", mint);
        label(200, 146, "D-pad Up   MP3   /   Down   Ogg", white);
        char offset[64];
        std::snprintf(offset, sizeof(offset), "L / R   Timing offset: %+d ms", app.controls.offset);
        label(200, 183, offset, mint);
        return;
    }
    playfield(true);
}

void Renderer::tablet()
{
    if (app.browsing) {
        if (app.songs.empty()) {
            label(160, 106, "B   Practice", mint);
            return;
        }
        label(160, 45, "Standard chart", mint, .62f);
        label(160, 161, app.controls.noFail ? "X   No Fail: ON" : "X   No Fail: OFF", mint);
        if (app.saveFailed)
            label(160, 205, "Could not save settings", coral, .42f);
        label(160, 94, "D-pad   Song / difficulty", white);
        label(160, 134, "A   Play      B   Practice", white);
        if (app.loadFailed)
            label(160, 181, "Cannot read chart", coral);
        return;
    }
    if (app.rhythm && app.chart.finished()) {
        label(160, 104, app.mapped() ? "A   Retry      B   Songs" : "A   Retry      B   Exit", mint, .6f);
        return;
    }
    char message[80];
    std::snprintf(message, sizeof(message), "1   %s       /       2   %s",
                  keys[app.controls.buttons[0]].name, keys[app.controls.buttons[1]].name);
    if (app.game.paused) {
        if (app.binding < 0)
            label(160, 184, "Tap screen for songs", mint, .44f);
        label(160, 12, "D-pad Left / Right   Change mode", white, .43f);
        label(160, 35, modeName(), mint, .72f);
        if (app.saveFailed)
            label(160, 205, "Could not save controls to SD", coral, .42f);
        if (app.controls.mode == Mode::Touch) {
            label(160, 103, "Tap targets on the lower screen.", white);
            label(160, 133, "Lift between hits.", white);
            return;
        }
        label(160, 79, message, white, .65f);
        if (app.binding < 0) {
            label(160, 128, "X   Change 1       Y   Change 2", white);
        } else {
            label(160, 128, app.binding ? "Press an unused button for 2" : "Press an unused button for 1", mint);
        }
        label(160, 165, "L / R / D-pad / A / B / X / Y", white, .4f);
        return;
    }
    if (app.controls.mode != Mode::Tablet) {
        C2D_DrawRectSolid(0, 0, 0, 320, 240, panel);
        playfield(false);
        return;
    }
    for (int column = 0; column < 320; column += 20)
        C2D_DrawRectSolid(column, 0, 0, 1, 240, grid);
    for (int row = 0; row < 240; row += 20)
        C2D_DrawRectSolid(0, row, 0, 320, 1, grid);
    label(160, 6, app.debug ? stats : message, mint, .4f);
    if (app.streaming && !app.rhythm)
        playbackInfo(160);
    label(160, 218, "START   Pause      SELECT   Stats", white, .4f);
    for (int index = app.length - 1; index >= 0; --index) {
        Point point = screen(app.trail[index], false);
        C2D_DrawCircleSolid(point.horizontal, point.vertical, 0, 4 - index * .4f, mint);
    }
    cursor(false);
}

}
