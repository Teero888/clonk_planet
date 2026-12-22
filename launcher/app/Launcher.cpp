#include "Launcher.h"
#include "GroupEdit.h"
#include "Registration.h"

#include <StdIniRegistry.h>

namespace launcher {

namespace {
std::string base_dir, data_dir;
ConfigManager configuration;
} // namespace

bool init(const std::string &dir) {
  base_dir = dir;
  data_dir = joinPath(dir, PLANET_DATA_DIR);
  // the user's clonk.ini, created from the defaults in the game's files
  return configuration.load(CStdIniRegistry::PrepareUserConfig(joinPath(data_dir, "clonk.ini")));
}

const std::string &baseDir() { return base_dir; }
const std::string &dataDir() { return data_dir; }
void setDataDir(const std::string &dir) { data_dir = dir; }

ConfigManager &config() { return configuration; }

std::string cfg(const std::string &key, const std::string &def) { return configuration.getValue(key, def); }

int cfgInt(const std::string &key, int def) {
  const std::string v = cfg(key);
  if (v.empty())
    return def;
  try {
    return std::stoi(v);
  } catch (...) {
    return def;
  }
}

void setCfg(const std::string &key, const std::string &value) { configuration.setValue(key, value); }

bool config_read_only = false;

void saveConfig() {
  if (!config_read_only)
    configuration.save();
}

void setConfigReadOnly(bool on) { config_read_only = on; }

bool developerMode() { return cfg("Developer\\Active", "0") == "1"; }

namespace {
bool assume_registered = false;
}
void assumeRegistered(bool on) { assume_registered = on; }
bool registered() { return assume_registered || registration::isRegistered(); }

std::string language() { return cfg("General\\Language", "US"); }

std::vector<std::string> splitList(const std::string &list) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= list.size()) {
    size_t end = list.find(';', start);
    if (end == std::string::npos)
      end = list.size();
    if (end > start)
      out.push_back(list.substr(start, end - start));
    start = end + 1;
  }
  return out;
}

std::string joinList(const std::vector<std::string> &list) {
  std::string out;
  for (const std::string &s : list) {
    if (!out.empty())
      out += ';';
    out += s;
  }
  return out;
}

} // namespace launcher
