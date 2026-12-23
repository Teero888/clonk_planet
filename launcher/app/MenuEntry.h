/* The launcher's entry in the application menus of Linux desktops: a program file cannot have an
   icon there, the desktop takes it from ~/.local/share/applications/clonk_launcher.desktop. */

#pragma once

#include <string>

// Writes the entry on the first start and when the game folder has moved. An entry that the user
// deleted or replaced stays that way. Returns whether it was written.
bool updateMenuEntry(const std::string &program, const std::string &icon);
