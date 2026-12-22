#include "Color.h"

namespace ui {

namespace {

const Color xp_colors[SYSCOLOR_COUNT] = {
    rgb(212, 208, 200), // SCROLLBAR
    rgb(0, 78, 152),    // BACKGROUND
    rgb(0, 84, 227),    // ACTIVECAPTION
    rgb(122, 150, 223), // INACTIVECAPTION
    rgb(255, 255, 255), // MENU
    rgb(255, 255, 255), // WINDOW
    rgb(0, 0, 0),       // WINDOWFRAME
    rgb(0, 0, 0),       // MENUTEXT
    rgb(0, 0, 0),       // WINDOWTEXT
    rgb(255, 255, 255), // CAPTIONTEXT
    rgb(212, 208, 200), // ACTIVEBORDER
    rgb(212, 208, 200), // INACTIVEBORDER
    rgb(128, 128, 128), // APPWORKSPACE
    rgb(49, 106, 197),  // HIGHLIGHT
    rgb(255, 255, 255), // HIGHLIGHTTEXT
    rgb(236, 233, 216), // BTNFACE
    rgb(172, 168, 153), // BTNSHADOW
    rgb(172, 168, 153), // GRAYTEXT
    rgb(0, 0, 0),       // BTNTEXT
    rgb(216, 228, 248), // INACTIVECAPTIONTEXT
    rgb(255, 255, 255), // BTNHIGHLIGHT
    rgb(113, 111, 100), // 3DDKSHADOW
    rgb(241, 239, 226), // 3DLIGHT
    rgb(0, 0, 0),       // INFOTEXT
    rgb(255, 255, 225), // INFOBK
    rgb(181, 181, 181), // (25, unused)
    rgb(0, 0, 128),     // HOTLIGHT
    rgb(61, 149, 255),  // GRADIENTACTIVECAPTION
    rgb(157, 185, 235), // GRADIENTINACTIVECAPTION
    rgb(49, 106, 197),  // MENUHILIGHT
    rgb(236, 233, 216), // MENUBAR
};

const Color win98_colors[SYSCOLOR_COUNT] = {
    rgb(192, 192, 192), // SCROLLBAR
    rgb(0, 128, 128),   // BACKGROUND
    rgb(0, 0, 128),     // ACTIVECAPTION
    rgb(128, 128, 128), // INACTIVECAPTION
    rgb(192, 192, 192), // MENU
    rgb(255, 255, 255), // WINDOW
    rgb(0, 0, 0),       // WINDOWFRAME
    rgb(0, 0, 0),       // MENUTEXT
    rgb(0, 0, 0),       // WINDOWTEXT
    rgb(255, 255, 255), // CAPTIONTEXT
    rgb(192, 192, 192), // ACTIVEBORDER
    rgb(192, 192, 192), // INACTIVEBORDER
    rgb(128, 128, 128), // APPWORKSPACE
    rgb(0, 0, 128),     // HIGHLIGHT
    rgb(255, 255, 255), // HIGHLIGHTTEXT
    rgb(192, 192, 192), // BTNFACE
    rgb(128, 128, 128), // BTNSHADOW
    rgb(128, 128, 128), // GRAYTEXT
    rgb(0, 0, 0),       // BTNTEXT
    rgb(192, 192, 192), // INACTIVECAPTIONTEXT
    rgb(255, 255, 255), // BTNHIGHLIGHT
    rgb(0, 0, 0),       // 3DDKSHADOW
    rgb(192, 192, 192), // 3DLIGHT
    rgb(0, 0, 0),       // INFOTEXT
    rgb(255, 255, 225), // INFOBK
    rgb(192, 192, 192), // (25, unused)
    rgb(0, 0, 128),     // HOTLIGHT
    rgb(16, 132, 208),  // GRADIENTACTIVECAPTION
    rgb(181, 181, 181), // GRADIENTINACTIVECAPTION
    rgb(0, 0, 128),     // MENUHILIGHT
    rgb(192, 192, 192), // MENUBAR
};

// Windows XP's scheme with neutral grays in place of its cream
Color clonkColor(int index) {
  switch (index) {
  case COLOR_SCROLLBAR:
  case COLOR_ACTIVEBORDER:
  case COLOR_INACTIVEBORDER: return rgb(192, 192, 192);
  case COLOR_BTNFACE: return rgb(212, 212, 212);
  case COLOR_MENU:
  case COLOR_MENUBAR:
  case COLOR_INFOBK: return rgb(229, 229, 229);
  case COLOR_BTNSHADOW: return rgb(150, 150, 150);
  case COLOR_GRAYTEXT: return rgb(136, 136, 136);
  case COLOR_3DDKSHADOW: return rgb(96, 96, 96);
  case COLOR_3DLIGHT: return rgb(236, 236, 236);
  default: return xp_colors[index];
  }
}

ColorScheme scheme = ColorScheme::WindowsXP;

} // namespace

void setColorScheme(ColorScheme s) { scheme = s; }
ColorScheme colorScheme() { return scheme; }

Color sysColor(int index) {
  if (index < 0 || index >= SYSCOLOR_COUNT)
    return rgb(0, 0, 0);
  if (scheme == ColorScheme::Clonk)
    return clonkColor(index);
  return (scheme == ColorScheme::WindowsXP ? xp_colors : win98_colors)[index];
}

} // namespace ui
