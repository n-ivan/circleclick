#pragma once

#include <string>

namespace practice::paths {

inline constexpr char root[] = "sdmc:/circleclick";
inline const std::string songs = std::string(root) + "/Songs";
inline const std::string inbox = std::string(root) + "/Import";
inline const std::string skins = std::string(root) + "/Skins";

}
