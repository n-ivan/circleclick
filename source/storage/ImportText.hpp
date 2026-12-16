#pragma once

#include <string_view>

namespace Import::detail
{
inline std::size_t utf8Width(std::string_view text)
{
    if (text.empty())
        return 0;
    const auto first = static_cast<unsigned char>(text.front());
    if (first < 0x80)
        return 1;
    if (first < 0xc2 || first > 0xf4)
        return 0;
    const std::size_t width = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    if (text.size() < width)
        return 0;
    const auto second = static_cast<unsigned char>(text[1]);
    if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second >= 0xa0) ||
        (first == 0xf0 && second < 0x90) || (first == 0xf4 && second >= 0x90))
        return 0;
    for (std::size_t i = 1; i < width; ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80)
            return 0;
    }
    return width;
}

inline bool validUtf8(std::string_view text)
{
    while (!text.empty()) {
        const auto width = utf8Width(text);
        if (!width)
            return false;
        text.remove_prefix(width);
    }
    return true;
}
}
