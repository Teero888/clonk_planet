/* The Clonk look of the standard controls: stone buttons, light marble surfaces and dark marble
   tracks from the game's textures, with the gray color scheme. Without textures (the toolkit's
   tests) the controls are drawn in the classic Windows look. */

#pragma once

#include "Canvas.h"

#include <string>

namespace ui {

class Font;

// The textures stay with the caller. Also selects ColorScheme::Clonk.
void setTheme(const Image *stone, const Image *marble, const Image *dark_marble);
bool themed();

// These need a theme.
// A raised or pushed in stone block, the texture centered on it
void themeStone(Canvas &c, const Rect &r, bool pushed = false);
// Light marble (menus, read only and disabled fields, tool tips), dark marble (tracks)
void themeMarble(Canvas &c, const Rect &r);
void themeDarkMarble(Canvas &c, const Rect &r, Point origin);
// Black or, disabled, gray text with the white shadow of the skinned buttons
void themeText(Canvas &c, const Font &f, const std::string &text, const Rect &r, unsigned format, bool enabled = true);

} // namespace ui
