/* Colors (0xAARRGGBB) and the system colors (GetSysColor) the standard controls are drawn with. */

#pragma once

#include <stdint.h>

namespace ui {

using Color = uint32_t;

constexpr Color rgb(int r, int g, int b) { return 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b; }
constexpr Color argb(int a, int r, int g, int b) { return (uint32_t)a << 24 | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b; }
constexpr int red(Color c) { return c >> 16 & 0xFF; }
constexpr int green(Color c) { return c >> 8 & 0xFF; }
constexpr int blue(Color c) { return c & 0xFF; }
constexpr int alpha(Color c) { return c >> 24; }
// A Win32 COLORREF (0x00BBGGRR)
constexpr Color fromColorRef(uint32_t c) { return rgb(c & 0xFF, c >> 8 & 0xFF, c >> 16 & 0xFF); }

// GetSysColor indices
enum SysColor {
  COLOR_SCROLLBAR = 0,
  COLOR_BACKGROUND = 1,
  COLOR_ACTIVECAPTION = 2,
  COLOR_INACTIVECAPTION = 3,
  COLOR_MENU = 4,
  COLOR_WINDOW = 5,
  COLOR_WINDOWFRAME = 6,
  COLOR_MENUTEXT = 7,
  COLOR_WINDOWTEXT = 8,
  COLOR_CAPTIONTEXT = 9,
  COLOR_ACTIVEBORDER = 10,
  COLOR_INACTIVEBORDER = 11,
  COLOR_APPWORKSPACE = 12,
  COLOR_HIGHLIGHT = 13,
  COLOR_HIGHLIGHTTEXT = 14,
  COLOR_BTNFACE = 15,
  COLOR_BTNSHADOW = 16,
  COLOR_GRAYTEXT = 17,
  COLOR_BTNTEXT = 18,
  COLOR_INACTIVECAPTIONTEXT = 19,
  COLOR_BTNHIGHLIGHT = 20,
  COLOR_3DDKSHADOW = 21,
  COLOR_3DLIGHT = 22,
  COLOR_INFOTEXT = 23,
  COLOR_INFOBK = 24,
  COLOR_HOTLIGHT = 26,
  COLOR_GRADIENTACTIVECAPTION = 27,
  COLOR_GRADIENTINACTIVECAPTION = 28,
  COLOR_MENUHILIGHT = 29,
  COLOR_MENUBAR = 30,
  SYSCOLOR_COUNT = 31,
  // aliases of winuser.h
  COLOR_3DFACE = COLOR_BTNFACE,
  COLOR_3DSHADOW = COLOR_BTNSHADOW,
  COLOR_3DHIGHLIGHT = COLOR_BTNHIGHLIGHT,
  COLOR_3DHILIGHT = COLOR_BTNHIGHLIGHT,
  COLOR_BTNHILIGHT = COLOR_BTNHIGHLIGHT
};

enum class ColorScheme {
  WindowsXP, // the default scheme of Windows XP (Luna), which the reference screenshots show
  Windows98, // "Windows Standard" of Windows 98
  Clonk,     // grays of the game's stone and marble (setTheme)
};

void setColorScheme(ColorScheme scheme);
ColorScheme colorScheme();
Color sysColor(int index);

} // namespace ui
