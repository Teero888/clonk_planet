/* State of the whole launcher (the original's CClonkApp): the configuration shared with the
   engine (clonk.ini, the registry of the original) and the directories. */

#pragma once

#include "ConfigManager.h"

#include <string>
#include <vector>

namespace launcher {

// dir: the directory of the executable, with the game's files in planet_data
bool init(const std::string &dir);

const std::string &baseDir();
// The root of the tree: the game's planet_data unless set
const std::string &dataDir();
void setDataDir(const std::string &dir);

ConfigManager &config();
std::string cfg(const std::string &key, const std::string &def = {});
int cfgInt(const std::string &key, int def = 0);
void setCfg(const std::string &key, const std::string &value);
void saveConfig();
// Nothing is written to the configuration (offscreen test renders)
void setConfigReadOnly(bool on);

// Developer\Active (developer mode enabled in the options)
bool developerMode();
// C4Config::Registered (General\Name and General\Code)
bool registered();
// Tests: behave as if registered
void assumeRegistered(bool on);
std::string language();

// ';' separated lists of the config (Explorer\Participants, Explorer\Definitions)
std::vector<std::string> splitList(const std::string &list);
std::string joinList(const std::vector<std::string> &list);

} // namespace launcher
