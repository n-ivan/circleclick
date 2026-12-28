#include "storage/Skins.hpp"
#include "storage/Files.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>

namespace practice {
namespace {

std::string folded(std::string_view text)
{
    std::string result(text);
    for (char& ch : result)
        if (ch >= 'A' && ch <= 'Z')
            ch += 'a' - 'A';
    return result;
}

std::string_view trimmed(std::string_view text)
{
    constexpr std::string_view space = " \t\r\n";
    const auto start = text.find_first_not_of(space);
    return start == text.npos ? std::string_view{} : text.substr(start, text.find_last_not_of(space) - start + 1);
}

std::optional<int> number(std::string_view text)
{
    text = trimmed(text);
    int value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() ? std::optional(value) : std::nullopt;
}

std::optional<Color> color(std::string_view text)
{
    unsigned char channels[3];
    for (auto& channel : channels) {
        const auto comma = text.find(',');
        const auto value = number(text.substr(0, comma));
        if (!value || *value < 0 || *value > 255)
            return {};
        channel = *value;
        text = comma == text.npos ? std::string_view{} : text.substr(comma + 1);
    }
    return Color{channels[0], channels[1], channels[2]};
}

bool colourful(Color c)
{
    return std::max({c.red, c.green, c.blue}) - std::min({c.red, c.green, c.blue}) >= 40;
}

// Paths by their folded name, relative to the skin. Reading a folder once is much faster on
// the console than looking for each possible file, and it matches FAT's case rules on the host.
using Index = std::map<std::string, std::string>;

void index(const std::string& folder, const std::string& prefix, Index& files, std::vector<std::string>* folders = nullptr)
{
    files::list(folder, [&](const files::Entry& entry) {
        if (entry.kind == files::Kind::File && entry.bytes)
            files.emplace(prefix + folded(entry.name), folder + "/" + std::string(entry.name));
        else if (folders && entry.kind == files::Kind::Directory && entry.name.front() != '.')
            folders->emplace_back(entry.name);
        return true;
    });
}

std::string readText(const std::string& path)
{
    std::string text(64 * 1024, '\0');
    files::File file(std::fopen(path.c_str(), "rb"));
    text.resize(file ? std::fread(text.data(), 1, text.size(), file.get()) : 0);
    return text;
}

struct Name { SkinPart part; const char* file; const char* firstFrame; };
constexpr Name names[] = {
    {SkinPart::Circle, "hitcircle", nullptr},
    {SkinPart::Overlay, "hitcircleoverlay", "hitcircleoverlay-0"},
    {SkinPart::Approach, "approachcircle", nullptr},
    {SkinPart::Ball, "sliderb0", "sliderb"},
    {SkinPart::Follow, "sliderfollowcircle", "sliderfollowcircle-0"},
    {SkinPart::Reverse, "reversearrow", nullptr},
    {SkinPart::Tick, "sliderscorepoint", nullptr},
    {SkinPart::Cursor, "cursor", nullptr},
    {SkinPart::CursorMiddle, "cursormiddle", nullptr},
    {SkinPart::Trail, "cursortrail", nullptr},
};

}

SkinConfig SkinConfig::parse(std::string_view text)
{
    SkinConfig config;
    std::array<std::optional<Color>, 8> combo;
    std::optional<Color> glow;
    std::string section;
    if (text.substr(0, 3) == "\xef\xbb\xbf")
        text.remove_prefix(3);
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto line = trimmed(text.substr(0, end));
        text = end == text.npos ? std::string_view{} : text.substr(end + 1);
        line = trimmed(line.substr(0, line.find("//")));
        if (line.empty())
            continue;
        if (line.front() == '[') {
            section = folded(line);
            continue;
        }
        const auto colon = line.find(':');
        if (colon == line.npos)
            continue;
        const auto key = folded(trimmed(line.substr(0, colon)));
        const auto value = trimmed(line.substr(colon + 1));
        if (section == "[general]") {
            if (key == "name")
                config.name = value;
            else if (key == "author")
                config.author = value;
            else if (key == "cursorcentre")
                config.centredCursor = value != "0";
        } else if (section == "[fonts]") {
            if (key == "hitcircleprefix" && !value.empty())
                config.numbers = value;
            else if (key == "hitcircleoverlap")
                config.overlap = std::clamp(number(value).value_or(config.overlap), -256, 256);
        } else if (section == "[colours]") {
            const auto parsed = color(value);
            if (key.size() == 6 && key.compare(0, 5, "combo") == 0 && key[5] >= '1' && key[5] <= '8')
                combo[key[5] - '1'] = parsed;
            else if (key == "sliderborder")
                config.border = parsed;
            else if (key == "slidertrackoverride")
                config.track = parsed;
            else if (key == "menuglow")
                glow = parsed;
        } else if (section == "[circleclick]" && key == "menuaccent") {
            config.accent = color(value);
        }
    }
    for (const auto& item : combo)
        if (item)
            config.combo.push_back(*item);
    // osu! has no menu accent. Its logo glow and combo colours carry a skin's look instead,
    // but black, grey and white would leave nothing to highlight with.
    if (!config.accent && glow && colourful(*glow))
        config.accent = glow;
    for (const auto& item : config.combo)
        if (!config.accent && colourful(item))
            config.accent = item;
    return config;
}

bool Skin::load(const std::string& folder)
{
    *this = {};
    auto root = folder;
    Index files;
    std::vector<std::string> folders;
    index(root, {}, files, &folders);
    const auto usable = [](const auto& item) { return usedBySkin(item.first); };
    // Some archives wrap the whole skin in one more folder.
    if (std::none_of(files.begin(), files.end(), usable) && folders.size() == 1) {
        root += "/" + folders.front();
        files.clear();
        index(root, {}, files);
    }
    if (const auto ini = files.find("skin.ini"); ini != files.end())
        config = SkinConfig::parse(readText(ini->second));

    const auto find = [&](SkinImage& image, const std::string& name) {
        for (int density : {1, 2}) {
            const auto file = files.find(name + (density == 2 ? "@2x.png" : ".png"));
            if (image.path.empty() && file != files.end())
                image = {file->second, density};
        }
    };
    bool found = false;
    for (const auto& name : names) {
        auto& image = images[int(name.part)];
        find(image, name.file);
        if (name.firstFrame)
            find(image, name.firstFrame);
        found |= !image.path.empty();
    }

    // Number fonts can live in a subfolder of the skin, but not outside it.
    auto numbers = config.numbers;
    std::replace(numbers.begin(), numbers.end(), '\\', '/');
    const auto prefix = folded(numbers);
    if (prefix.find("..") == prefix.npos && prefix.find(':') == prefix.npos && prefix.front() != '/') {
        if (const auto slash = prefix.rfind('/'); slash != prefix.npos)
            index(root + "/" + numbers.substr(0, slash), prefix.substr(0, slash + 1), files);
        for (int digit = 0; digit < 10; ++digit)
            find(images[int(SkinPart::Digit) + digit], prefix + "-" + std::to_string(digit));
        // A font with gaps would mix two styles in one number.
        const auto digits = images.begin() + int(SkinPart::Digit);
        if (std::any_of(digits, images.end(), [](const auto& image) { return image.path.empty(); }))
            std::fill(digits, images.end(), SkinImage{});
        else
            found = true;
    }
    return found || !config.combo.empty() || config.border || config.track || config.accent;
}

std::vector<std::string> listSkins(const std::string& directory)
{
    std::vector<std::string> names;
    files::list(directory, [&](const files::Entry& entry) {
        if (entry.kind == files::Kind::Directory && entry.name.front() != '.')
            names.emplace_back(entry.name);
        return true;
    });
    std::sort(names.begin(), names.end(), [](const auto& left, const auto& right) {
        const auto a = folded(left), b = folded(right);
        return a != b ? a < b : left < right;
    });
    return names;
}

// Stops at the first image that every skin names the same way. Most skins need only one short
// look, while loading one also reads its settings, which is slow on the SD card.
static bool hasNamedImage(const std::string& folder)
{
    bool found = false;
    files::list(folder, [&](const files::Entry& entry) {
        auto name = folded(entry.name);
        const auto end = name.rfind(".png");
        if (entry.kind != files::Kind::File || end == name.npos || end + 4 != name.size())
            return true;
        name.resize(end);
        if (end > 3 && name.compare(end - 3, 3, "@2x") == 0)
            name.resize(end - 3);
        found = std::any_of(std::begin(names), std::end(names), [&](const Name& item) {
            return name == item.file || (item.firstFrame && name == item.firstFrame);
        });
        return !found;
    });
    return found;
}

std::vector<std::string> usableSkins(const std::string& directory, const std::atomic<bool>* cancel)
{
    auto names = listSkins(directory);
    names.erase(std::remove_if(names.begin(), names.end(), [&](const std::string& name) {
        const auto folder = directory + "/" + name;
        return (cancel && *cancel) || (!hasNamedImage(folder) && !Skin{}.load(folder));
    }), names.end());
    return names;
}

bool usedBySkin(std::string_view path)
{
    auto name = folded(path.substr(path.find_last_of('/') + 1));
    if (name == "skin.ini")
        return true;
    const auto strip = [&](std::string_view suffix) {
        if (name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
            return false;
        name.resize(name.size() - suffix.size());
        return true;
    };
    if (!strip(".png"))
        return false;
    strip("@2x");
    // The number font can have any name, so keep everything that ends like a digit.
    if (name.size() > 2 && name[name.size() - 2] == '-' && name.back() >= '0' && name.back() <= '9')
        return true;
    return std::any_of(std::begin(names), std::end(names), [&](const Name& item) {
        return name == item.file || (item.firstFrame && name == item.firstFrame);
    });
}

Color menuAccent(Color color)
{
    const auto linear = [](float value) {
        value /= 255;
        return value <= .04045f ? value / 12.92f : std::pow((value + .055f) / 1.055f, 2.4f);
    };
    // White on this range has at least 3:1 contrast, and the range itself at least 2.5:1 on navy.
    constexpr float darkest = .11f, lightest = .30f;
    float red = color.red, green = color.green, blue = color.blue;
    for (int step = 0; step < 64; ++step) {
        const float light = .2126f * linear(red) + .7152f * linear(green) + .0722f * linear(blue);
        if (light >= darkest && light <= lightest)
            break;
        const float target = light > lightest ? 0 : 255;
        for (float* channel : {&red, &green, &blue})
            *channel += (target - *channel) * .04f;
    }
    return {static_cast<unsigned char>(red), static_cast<unsigned char>(green), static_cast<unsigned char>(blue)};
}

}
