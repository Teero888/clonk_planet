/* The help of the original launcher (Planet.hlp, converted to HTML in launcher/data/help): the Help Topics
   dialog, the window with a topic and the popups of the context help. The original leaves them to
   WinHelp; here they have the look of the launcher's dialogs.

   The original calls WinHelp with HELP_FINDER (Help > Contents, the help button of the quick
   start), HELP_CONTEXTPOPUP with the control id (WM_HELP of the main window and of the dialogs
   3009, 3023, 3027, 3028) and HELP_CONTEXT (0x20bd6: the registration's help button). */

#pragma once

#include "Geometry.h"

#include <memory>
#include <string>

namespace ui {
class Window;
}

namespace help {

// Help Topics (contents and index); the chosen topic opens in the help window
void showContents(ui::Window *owner);
// HELP_CONTEXT: the topic of a context id, or Help Topics if there is none
void showContext(ui::Window *owner, unsigned context);
// HELP_CONTEXTPOPUP: the help of a control below a point of the window. False if it has none.
bool showPopup(ui::Window *owner, int control_id, ui::Point pos);
// F1 in a dialog: the help of the control under the mouse, else of the one with the focus
bool contextHelp(ui::Window *w);
// For renders: the Help Topics dialog, or the help window with a topic file
std::unique_ptr<ui::Window> testWindow(ui::Window *owner, const std::string &topic);
// HELP_QUIT: closes the help window
void quit();

} // namespace help
