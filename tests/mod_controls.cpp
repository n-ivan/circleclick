#include <doctest/doctest.h>
#include "core/Menu.hpp"
#include "core/ModsMenu.hpp"
#include "graphics/ModEffects.hpp"
#include "input/Controls.hpp"
#include <cstdio>

using namespace practice;

TEST_CASE("Mods - library X and touch open the same selector and preserve the chosen chart")
{
    Menu menu;
    std::vector<Beatmap> maps(12);
    menu.group(maps);
    menu.show(Page::Library);
    menu.press(Button::Confirm);
    for (int step = 0; step < 8; ++step)
        menu.press(Button::Down);
    for (int frame = 0; frame < 30; ++frame)
        menu.tick();
    REQUIRE(menu.onDifficulty);
    REQUIRE(menu.scrollPosition() > 0);
    int chart = menu.selected(), scroll = menu.scrollPosition();

    auto tap = [&](int x, int y) {
        REQUIRE(menu.touch(true, x, y) == Action::None);
        return menu.touch(false, 0, 0);
    };
    CHECK(menu.press(Button::Toggle) == Action::None);
    REQUIRE(menu.page == Page::Mods);
    CHECK(menu.press(Button::Confirm) == Action::ToggleMod);
    CHECK(ModsMenu::choices[menu.focus].mod == Mod::NoFail);
    menu.press(Button::Right);
    CHECK(menu.press(Button::Confirm) == Action::ToggleMod);
    CHECK(ModsMenu::choices[menu.focus].mod == Mod::Autoplay);
    menu.press(Button::Down);
    CHECK(ModsMenu::choices[menu.focus].mod == Mod::HardRock);
    CHECK(menu.press(Button::Favourite) == Action::None);
    CHECK(menu.press(Button::Back) == Action::None);
    REQUIRE(menu.page == Page::Library);
    CHECK(menu.selected() == chart);
    CHECK(menu.scrollPosition() == scroll);
    CHECK(menu.onDifficulty);
    CHECK(menu.press(Button::Confirm) == Action::Play);

    CHECK(tap(85, 15) == Action::None);
    REQUIRE(menu.page == Page::Mods);
    CHECK(tap(244, 130) == Action::ToggleMod);
    CHECK(ModsMenu::choices[menu.focus].mod == Mod::Flashlight);
    CHECK(tap(160, 130) == Action::None);
    menu.touch(true, 244, 130);
    menu.touch(true, 259, 130);
    CHECK(menu.touch(false, 0, 0) == Action::None);
    CHECK(tap(30, 210) == Action::ClearMods);
    menu.press(Button::Right);
    CHECK(menu.press(Button::Confirm) == Action::None);
    REQUIRE(menu.page == Page::Library);

    Menu empty;
    empty.show(Page::Library);
    empty.touch(true, 85, 15);
    CHECK(empty.touch(false, 0, 0) == Action::None);
    REQUIRE(empty.page == Page::Mods);
    empty.touch(true, 244, 210);
    CHECK(empty.touch(false, 0, 0) == Action::None);
    CHECK(empty.page == Page::Library);
}

TEST_CASE("Mods - No Fail stays in sync and conflicting changes stay valid")
{
    Controls controls;
    CHECK(controls.activeMods() == 0);
    REQUIRE(controls.setMods(Mod::Easy | Mod::Hidden | Mod::HalfTime));
    controls.noFail = true;
    CHECK(controls.activeMods() == (Mod::NoFail | Mod::Easy | Mod::Hidden | Mod::HalfTime));
    REQUIRE(controls.setMods(toggleMod(controls.activeMods(), Mod::HardRock)));
    CHECK(controls.activeMods() == (Mod::NoFail | Mod::HardRock | Mod::Hidden | Mod::HalfTime));
    REQUIRE(controls.setMods(toggleMod(controls.activeMods(), Mod::DoubleTime)));
    CHECK(controls.activeMods() == (Mod::NoFail | Mod::HardRock | Mod::Hidden | Mod::DoubleTime));
    CHECK_FALSE(controls.setMods(Mod::Easy | Mod::HardRock));
    CHECK(controls.activeMods() == (Mod::NoFail | Mod::HardRock | Mod::Hidden | Mod::DoubleTime));
    REQUIRE(controls.setMods(toggleMod(controls.activeMods(), Mod::NoFail)));
    CHECK_FALSE(controls.noFail);
    REQUIRE(controls.setMods(0));
    CHECK(controls.activeMods() == 0);
}

TEST_CASE("Mods - saved controls recover legacy No Fail and discard malformed mod masks")
{
    const char* path = "build/test-mod-controls.cfg";
    Controls controls;
    REQUIRE(controls.setMods(Mod::NoFail | Mod::Hidden | Mod::DoubleTime));
    REQUIRE(controls.save(path));
    Controls restored;
    REQUIRE(restored.load(path));
    CHECK(restored.noFail);
    CHECK(restored.activeMods() == controls.activeMods());

    auto write = [&](const char* content) {
        auto file = std::fopen(path, "w");
        REQUIRE(file);
        REQUIRE(std::fputs(content, file) >= 0);
        REQUIRE(std::fclose(file) == 0);
    };
    write("v1 0 0 1 -30 1\n");
    REQUIRE(restored.load(path));
    CHECK(restored.activeMods() == unsigned(Mod::NoFail));
    CHECK(restored.offset == -30);

    for (const char* invalid : {"6", "48", "256", "-8", "8bad", "0000000000000008"}) {
        char line[96];
        std::snprintf(line, sizeof(line), "v1 0 0 1 50 1 0 0 70 80 100 64 90 %s\n", invalid);
        write(line);
        REQUIRE(restored.load(path));
        CHECK(restored.activeMods() == unsigned(Mod::NoFail));
        CHECK(restored.offset == 50);
        CHECK(restored.uiVolume == 90);
    }
    write("v1 0 0 1 0 0 0 0 70 100 100 64 100 9\n");
    REQUIRE(restored.load(path));
    CHECK(restored.activeMods() == 0);
    write("v1 0 0 1 0 0 0 0 70 100 100 64 10008\n");
    REQUIRE(restored.load(path));
    CHECK(restored.activeMods() == 0);
    std::remove(path);
}

TEST_CASE("Mods - Hidden fades heads before a hit and slider tracks through their tails")
{
    for (int preempt : {450, 1200, 1800}) {
        CHECK(hiddenHeadOpacity(preempt + 1, preempt) == 0.f);
        CHECK(hiddenHeadOpacity(preempt, preempt) == 0.f);
        CHECK(hiddenHeadOpacity(preempt * 3 / 4, preempt) < 1.f);
        CHECK(hiddenHeadOpacity(preempt * 2 / 3, preempt) == 1.f);
        CHECK(hiddenHeadOpacity(preempt / 2, preempt) < 1.f);
        CHECK(hiddenHeadOpacity(preempt / 4, preempt) == 0.f);
        CHECK(hiddenHeadOpacity(-30, preempt) == 0.f);
        CHECK(hiddenTrackOpacity(-preempt, preempt, 800) == 0.f);
        CHECK(hiddenTrackOpacity(0, preempt, 800) == 1.f);
        CHECK(hiddenTrackOpacity(400, preempt, 800) == .5f);
        CHECK(hiddenTrackOpacity(800, preempt, 800) == 0.f);
    }
    CHECK(modTint(0xc8123456, .5f) == 0x64123456);
}

TEST_CASE("Mods - Flashlight shrinks with combo and widens after a break")
{
    CHECK(flashlightRadius(0) > flashlightRadius(100));
    CHECK(flashlightRadius(100) > flashlightRadius(200));
    CHECK(flashlightRadius(200) == flashlightRadius(400));
    CHECK(flashlightRadius(200) > 50.f);
    CHECK(flashlightRadius(0) == flashlightRadius(-1));
}
