#include <doctest/doctest.h>
#include "core/SkinMenu.hpp"
#include "input/Controls.hpp"
#include "storage/Skins.hpp"
#include "storage/Storage.hpp"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace practice;
namespace fs = std::filesystem;

namespace {
struct Folder {
    fs::path root = "build/skins-test-XXXXXX";
    Folder()
    {
        auto location = root.string();
        REQUIRE(mkdtemp(location.data()));
        root = location;
    }
    ~Folder() { fs::remove_all(root); }
    void write(const std::string& name, const std::string& text = "png")
    {
        fs::create_directories((root / name).parent_path());
        std::ofstream(root / name, std::ios::binary) << text;
    }
    std::string path(const std::string& name = {}) const { return name.empty() ? root.string() : (root / name).string(); }
};

SkinMenu opened(std::vector<std::string> names, const std::string& current)
{
    SkinMenu menu;
    menu.open(current);
    menu.fill(std::move(names));
    return menu;
}
}

TEST_CASE("Skins - settings are read past comments, odd spacing and values that make no sense")
{
    const auto config = SkinConfig::parse("\xef\xbb\xbf[General]\r\nName: Night Rail // v2\r\nAuthor:Someone\r\nCursorCentre: 0\r\n"
                                          "[Colours]\r\nCombo2 : 20, 200,40\r\nCombo1:255,0,0\r\nCombo3: 300,0,0\r\n"
                                          "SliderBorder: 1,2,3\r\nSliderTrackOverride: 4,5\r\n"
                                          "[Fonts]\r\nHitCirclePrefix: fonts\\hit\r\nHitCircleOverlap: 7\r\nbroken line\r\n");
    CHECK(config.name == "Night Rail");
    CHECK(config.author == "Someone");
    CHECK_FALSE(config.centredCursor);
    REQUIRE(config.combo.size() == 2);
    CHECK(config.combo[0].red == 255);
    CHECK(config.combo[1].green == 200);
    REQUIRE(config.border);
    CHECK(config.border->blue == 3);
    CHECK_FALSE(config.track);
    CHECK(config.numbers == "fonts\\hit");
    CHECK(config.overlap == 7);
}

TEST_CASE("Skins - the menu accent prefers an explicit choice, then a colourful glow, then a combo colour")
{
    const std::string combo = "[Colours]\nCombo1: 10,200,30\n";
    CHECK(SkinConfig::parse(combo).accent->green == 200);
    CHECK(SkinConfig::parse(combo + "MenuGlow: 0,78,155\n").accent->blue == 155);
    CHECK(SkinConfig::parse(combo + "MenuGlow: 0,0,0\n").accent->green == 200);
    CHECK(SkinConfig::parse(combo + "MenuGlow: 0,78,155\n[CircleClick]\nMenuAccent: 90,40,200\n").accent->red == 90);
    CHECK_FALSE(SkinConfig::parse("[Colours]\nCombo1: 255,255,255\n").accent);
}

TEST_CASE("Skins - white text stays readable on any accent")
{
    const auto linear = [](int value) { return std::pow((value / 255.f + .055f) / 1.055f, 2.4f); };
    for (Color color : {Color{255, 255, 255}, Color{0, 0, 0}, Color{255, 255, 0}, Color{0, 0, 90}, Color{77, 246, 200}}) {
        const auto accent = menuAccent(color);
        const float light = .2126f * linear(accent.red) + .7152f * linear(accent.green) + .0722f * linear(accent.blue);
        CAPTURE(int(color.red));
        CHECK(1.05f / (light + .05f) >= 2.9f);
        CHECK((light + .05f) / .056f >= 2.4f);
    }
    // The built-in pink is already in range and must not shift.
    const auto pink = menuAccent({248, 10, 100});
    CHECK(pink.red == 248);
    CHECK(pink.blue == 100);
}

TEST_CASE("Skins - images are found whatever their case, and high resolution files fill gaps")
{
    Folder folder;
    folder.write("HitCircle.PNG");
    folder.write("hitcircle@2x.png");
    folder.write("cursor@2x.png");
    folder.write("sliderb.png");
    folder.write("sliderb0.png");
    folder.write("approachcircle.png", "");
    Skin skin;
    REQUIRE(skin.load(folder.path()));
    CHECK(skin.image(SkinPart::Circle).density == 1);
    CHECK(skin.image(SkinPart::Cursor).density == 2);
    CHECK(skin.image(SkinPart::Ball).path == folder.path("sliderb0.png"));
    CHECK(skin.image(SkinPart::Approach).path.empty());
}

TEST_CASE("Skins - numbers load from a subfolder as a complete set and never from outside the skin")
{
    Folder folder;
    for (int digit = 0; digit < 10; ++digit) {
        folder.write("skin/Fonts/Hit-" + std::to_string(digit) + ".png");
        folder.write("outside-" + std::to_string(digit) + ".png");
    }
    folder.write("skin/cursor.png");
    folder.write("skin/skin.ini", "[Fonts]\nHitCirclePrefix: Fonts\\hit\n");
    Skin skin;
    REQUIRE(skin.load(folder.path("skin")));
    CHECK(skin.image(SkinPart::Digit, 9).path == folder.path("skin/Fonts/Hit-9.png"));

    folder.write("skin/skin.ini", "[Fonts]\nHitCirclePrefix: ..\\outside\n");
    REQUIRE(skin.load(folder.path("skin")));
    CHECK(skin.image(SkinPart::Digit, 0).path.empty());

    folder.write("skin/skin.ini", "[Fonts]\nHitCirclePrefix: few\n");
    folder.write("skin/few-1.png");
    REQUIRE(skin.load(folder.path("skin")));
    CHECK(skin.image(SkinPart::Digit, 1).path.empty());
}

TEST_CASE("Skins - a skin wrapped in one more folder still loads, and an unrelated folder does not")
{
    Folder folder;
    folder.write("wrapped/My Skin/hitcircle.png");
    folder.write("wrapped/readme.txt");
    folder.write("sounds/normal-hitnormal.wav");
    Skin skin;
    CHECK(skin.load(folder.path("wrapped")));
    CHECK_FALSE(skin.load(folder.path("sounds")));
    CHECK_FALSE(skin.load(folder.path("missing")));
    CHECK(listSkins(folder.path()) == std::vector<std::string>{"sounds", "wrapped"});
    CHECK(usableSkins(folder.path()) == std::vector<std::string>{"wrapped"});
    CHECK(listSkins(folder.path("missing")).empty());
    CHECK(usableSkins(folder.path("missing")).empty());
}

TEST_CASE("Skins - the choice survives a restart, older settings files and unsafe names")
{
    Folder folder;
    const auto path = folder.path("controls.cfg");
    Controls saved, loaded;
    saved.skin = "Night Rail (v2) ";
    saved.uiVolume = 35;
    REQUIRE(saved.save(path.c_str()));
    REQUIRE(loaded.load(path.c_str()));
    CHECK(loaded.skin == saved.skin);
    CHECK(loaded.uiVolume == 35);

    folder.write("controls.cfg", "v1 0 0 1 0 0 0 0 70 100 100 64 100 0\n");
    REQUIRE(loaded.load(path.c_str()));
    CHECK(loaded.skin.empty());
    for (const char* name : {"../Songs", "..", "a/b", "sdmc:"}) {
        folder.write("controls.cfg", std::string("v1 0 0 1 0 0 0 0 70 100 100 64 100 0\nskin ") + name + "\n");
        REQUIRE(loaded.load(path.c_str()));
        CHECK(loaded.skin.empty());
    }
}

TEST_CASE("Skins - moving previews, Use keeps, and Back leaves the choice alone")
{
    auto menu = opened({"Ember", "Frost"}, "Frost");
    CHECK(menu.focused() == "Frost");
    CHECK(menu.press(Button::Up) == SkinMenu::Event::Moved);
    CHECK(menu.focused() == "Ember");
    CHECK(menu.press(Button::Confirm) == SkinMenu::Event::Use);
    CHECK(menu.active());
    CHECK(menu.tap(100, SkinMenu::top + 5) == SkinMenu::Event::Moved);
    CHECK(menu.focused().empty());
    CHECK(menu.press(Button::Up) == SkinMenu::Event::None);
    CHECK(menu.press(Button::Back) == SkinMenu::Event::Closed);
    CHECK_FALSE(menu.active());

    menu = opened({"Ember"}, "Removed since");
    CHECK(menu.focused().empty());
}

TEST_CASE("Skins - the list fills in around the chosen skin without losing the player's place")
{
    SkinMenu menu;
    menu.open("Frost");
    CHECK(menu.reading);
    CHECK(menu.focused() == "Frost");
    menu.fill({"Ember", "Frost", "Neon"});
    CHECK_FALSE(menu.reading);
    CHECK(menu.focused() == "Frost");
    CHECK(menu.focus == 2);

    // Moving before the rest arrive counts too.
    menu.open("Frost");
    menu.press(Button::Up);
    menu.fill({"Ember", "Frost"});
    CHECK(menu.focused().empty());
}

TEST_CASE("Skins - deleting asks first, starts on Cancel and never offers the built-in look")
{
    auto menu = opened({"Ember", "Frost"}, "");
    CHECK(menu.press(Button::Toggle) == SkinMenu::Event::None);
    CHECK_FALSE(menu.confirming);
    menu.press(Button::Down);
    menu.press(Button::Toggle);
    CHECK(menu.confirming);
    CHECK(menu.press(Button::Confirm) == SkinMenu::Event::Moved);
    CHECK_FALSE(menu.confirming);
    menu.press(Button::Toggle);
    CHECK(menu.tap(160, 160) == SkinMenu::Event::None);
    CHECK(menu.tap(200, 160) == SkinMenu::Event::Remove);
    menu.dropFocused();
    CHECK(menu.focused() == "Frost");
    CHECK(menu.names.size() == 2);
}

TEST_CASE("Skins - a long list scrolls with the focus and taps land on the visible rows")
{
    std::vector<std::string> names;
    for (int i = 0; i < 12; ++i)
        names.push_back("Skin " + std::to_string(10 + i));
    auto menu = opened(names, "Skin 21");
    CHECK(menu.first == 13 - SkinMenu::rows);
    menu.press(Button::Previous);
    CHECK(menu.focused() == "Skin 16");
    const int first = menu.first;
    menu.tap(100, SkinMenu::top + SkinMenu::step + 3);
    CHECK(menu.focus == first + 1);
    CHECK(menu.tap(100, SkinMenu::top + SkinMenu::height + 1) == SkinMenu::Event::None);
}

TEST_CASE("Skins - removing one leaves the others, songs and anything outside Skins")
{
    Folder folder;
    folder.write("Skins/Ember/fonts/hit-0.png");
    folder.write("Skins/Frost/cursor.png");
    folder.write("Songs/Ember/a.osu");
    Storage storage(folder.path());
    CHECK_FALSE(storage.removeSkin("../Songs"));
    CHECK_FALSE(storage.removeSkin(""));
    CHECK(storage.removeSkin("Ember"));
    CHECK_FALSE(fs::exists(folder.path("Skins/Ember")));
    CHECK(fs::exists(folder.path("Skins/Frost/cursor.png")));
    CHECK(fs::exists(folder.path("Songs/Ember/a.osu")));

    fs::create_directories(folder.path("Skins/.cc-import-3"));
    CHECK(storage.removeInterruptedImports());
    CHECK_FALSE(fs::exists(folder.path("Skins/.cc-import-3")));
    CHECK(storage.usage().skins == 3);
    CHECK(storage.resetAppData());
    CHECK_FALSE(fs::exists(folder.path("Skins")));
}
