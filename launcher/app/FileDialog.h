/* Choosing a program: a list of folders and files with the name below, in the look of the
   launcher's dialogs (the original opens the system's file dialog). */

#pragma once

#include <string>

namespace ui {
class Window;
}

// filter: "Description|*.exe||" as for CFileDialog. On Unix *.exe means the executable files.
// path: the start value, and the chosen file. False if cancelled.
bool openFileDialog(ui::Window *owner, const std::string &filter, std::string &path);
