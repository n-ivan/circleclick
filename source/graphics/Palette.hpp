#pragma once

#include <citro2d.h>

// Colours shared by the menus. Gameplay art keeps its own.
namespace practice::palette {

inline const u32 navy = C2D_Color32(15, 17, 51, 255);
inline const u32 dark = C2D_Color32(6, 8, 31, 255);
inline const u32 slate = C2D_Color32(56, 59, 105, 255);
inline const u32 lilac = C2D_Color32(182, 187, 243, 255);
inline const u32 pink = C2D_Color32(248, 10, 100, 255);
// Buttons and whatever has focus. A skin can change it, so read it while drawing.
inline u32 accent = pink;
inline const u32 cyan = C2D_Color32(23, 239, 246, 255);
inline const u32 white = C2D_Color32(255, 255, 255, 255);
// Warnings written on a dark background, where pink is hard to read.
inline const u32 alert = C2D_Color32(255, 106, 156, 255);
// Rows and buttons that reset or delete something.
inline const u32 danger = C2D_Color32(110, 24, 62, 255);

}
