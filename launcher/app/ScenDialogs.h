/* Entry points of the scenario dialogs: Scenario Properties (IDD 3027) and the object definitions
   of a scenario (IDD 3028). */

#pragma once

#include "ClonkDialog.h"
#include "GroupEdit.h"
#include "ImageList.h"
#include "ScenData.h"
#include "ScenPages.h"

#include <string>
#include <vector>

namespace ui {
class ListView;
class TabControl;
}

class ScenarioPropertiesDialog : public ClonkDialog {
public:
  enum { IDC_TABS = 2380 };
  explicit ScenarioPropertiesDialog(ui::Window *owner);

  // False if the scenario can't be read
  bool load(const ItemPath &scenario, const std::string &title);
  void showPage(int tab);
  ScenPage *pageOfTab(int tab) const;
  // After OK: writes the scenario (at path, a copy if it was original)
  bool save();
  const ItemPath &path() const { return path_; }

private:
  void accept();

  ItemPath path_;
  bool original_ = false;
  std::string title_, maker_;
  Scen::Core core_;
  ScenContext ctx_;
  ui::TabControl *tabs_;
  std::vector<ScenPage *> pages_; // Game, Equipment, Landscape, Weather, Environment
};

class ScenarioDefinitionsDialog : public ClonkDialog {
public:
  enum { IDC_USES = 2342, IDC_ACTIVATED = 2205, IDC_LOCAL = 2209, IDC_SPECIFIED = 2214, IDC_LIST = 2202, IDC_USE_ACTIVATED = 2072 };
  explicit ScenarioDefinitionsDialog(ui::Window *owner);

  bool load(const ItemPath &scenario, const std::string &title);
  bool save();

private:
  void addModule(const std::string &module);
  int mode() const; // 0 activated, 1 local only, 2 specified
  void updateEnable();
  void accept();

  ItemPath path_;
  bool original_ = false;
  std::string title_;
  Scen::Core core_;
  ui::ImageList states_;
  ui::ListView *list_;
  std::vector<std::string> modules_; // the list's modules as bytes
};

// ExplorerDlg properties handler (0x42e210). True if the scenario was saved; saved_to gets the path
// that was written: scenarios of original packs are saved as a copy in the working directory.
bool editScenarioProperties(ui::Window *owner, const ItemPath &scenario, const std::string &title, ItemPath *saved_to);
// [Definitions] LocalOnly / Definition1..10. True if saved.
bool editScenarioDefinitions(ui::Window *owner, const ItemPath &scenario, const std::string &title);
