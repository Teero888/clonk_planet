#include "MenuEntry.h"

#include "Launcher.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

const char *const CONFIG_KEY = "Launcher\\MenuEntry"; // the program of the last written entry
const char *const MARK = "X-ClonkPlanet-Generated=true";

// A string value: only the backslash needs an escape in a path
std::string value(const std::string &s) {
  std::string out;
  for (char c : s)
    out += c == '\\' ? std::string("\\\\") : std::string(1, c);
  return out;
}

// The program of Exec: quoted, % begins a field code
std::string command(const std::string &program) {
  std::string out = "\"";
  for (char c : program) {
    if (c == '"' || c == '`' || c == '$' || c == '\\')
      out += '\\';
    out += c;
    if (c == '%')
      out += c;
  }
  // GLib looks for the program before it decodes %%: not with env in front
  return (program.find('%') == std::string::npos ? "" : "env ") + value(out + "\"");
}

} // namespace

bool updateMenuEntry(const std::string &program, const std::string &icon) {
  namespace fs = std::filesystem;
  if (launcher::cfg(CONFIG_KEY) == program || program.find('\n') != std::string::npos)
    return false;
  const char *data = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
  fs::path dir;
  if (data && *data == '/')
    dir = data;
  else if (home && *home == '/')
    dir = fs::path(home) / ".local/share";
  else
    return false;
  dir /= "applications";
  // the name is the window's application id: Wayland desktops find the icon by it
  const fs::path file = dir / "clonk_launcher.desktop";
  std::error_code ec;
  if (fs::exists(fs::symlink_status(file, ec))) {
    std::ifstream in(file);
    const std::string old((std::istreambuf_iterator<char>(in)), {});
    if (old.find(MARK) == std::string::npos)
      return false; // not from here
  }
  fs::create_directories(dir, ec);
  std::ofstream out(file);
  // TryExec: menus leave the entry out when the game is gone
  out << "[Desktop Entry]\nType=Application\nName=Clonk Planet\nExec=" << command(program) << "\nTryExec=" << value(program)
      << "\nIcon=" << value(icon) << "\nCategories=Game;ActionGame;\nStartupWMClass=clonk_launcher\n" << MARK << "\n";
  out.close();
  if (!out)
    return false;
  launcher::setCfg(CONFIG_KEY, program);
  launcher::saveConfig();
  return true;
}
