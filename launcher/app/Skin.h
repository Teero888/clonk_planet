/* The Clonk Planet look: the marble background of the dialogs and the textured push buttons. */

#pragma once

#include "Canvas.h"
#include "Control.h"
#include "TabControl.h"

namespace skin {

// Bitmaps
enum { BMP_BUTTON = 1006, BMP_MARBLE = 1019, BMP_MARBLE_DARK = 1020 };

// The dialog background: the marble repeated from the client area's top left
void paintMarble(ui::Canvas &c, const ui::Rect &r, int bitmap = BMP_MARBLE);
// The skin of a dialog's or page's controls: textured push buttons, the frontend font, statics
// and frames on the marble, the sounds, owner drawn tab controls
void skinControls(ui::Widget *parent);
// Tab controls of the skinned dialogs (TCS_OWNERDRAWFIXED as in ScenarioPropertiesDlg): the
// frontend font, the tabs filled with the marble, the text with a white shadow
void skinTabControl(ui::TabControl *t);
// The owner drawn push button of the skinned dialogs
void drawButton(ui::Canvas &c, const ui::Button &b);
// Makes a template button a skinned button (owner draw, frontend font, click sound)
void skinButton(ui::Button *b);
// The sounds of the skinned check boxes and radio buttons
void skinCheckSounds(ui::Button *b);

} // namespace skin
