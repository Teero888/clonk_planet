/* Registration of the original Planet.exe: the check of player name and registration code
   (C4Config::IsRegistered, 0x404e10). The code is stored in General\Name and General\Code, the keys
   the engine reads. */

#pragma once

#include <string>

namespace ui {
class Window;
}

namespace registration {

// C4Config::IsRegistered(szName, szCode, szSecKey, fOld) (0x404e10) with the key of this version or
// of the previous version (old_version). UTF-8.
bool isValid(const std::string &name, const std::string &code, bool old_version = false);

// C4Config::Registered (0x404f80): the stored General\Name and General\Code
bool isRegistered();

// Options > Registration... (ExplorerDlg::On4006Clicked, RegistrationDlg IDD 3026). Stores and saves
// name and code when valid. True if the registration was accepted.
bool runDialog(ui::Window *owner);

} // namespace registration
