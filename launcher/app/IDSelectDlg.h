/* IDSelectDlg (IDD 3003): "Object selection: <caption>" - all definitions of a category as symbols
   or details (name, value, description). The selected objects are returned as an ID list with
   count 1 each (0x41ac50). */

#pragma once

#include "ClonkDialog.h"
#include "ScenData.h"

#include <memory>

class DefinitionDB;
struct Def;
namespace ui {
class ImageList;
class ListView;
}

class IDSelectDlg : public ClonkDialog {
public:
  enum { IDC_LIST = 2194, IDC_VIEW = 2347, IDC_SYMBOLS = 2218, IDC_DETAILS = 2206 };

  IDSelectDlg(ui::Window *owner, uint32_t category, const std::string &caption, const DefinitionDB *defs);
  ~IDSelectDlg() override;
  const Scen::IDList &selected() const { return selected_; }

  // 0 = symbols, 1 = details (0x41af40 / 0x41af30)
  void setViewMode(int mode);
  ui::ListView *listView() const { return list_; }

private:
  void sort(); // LVM_SORTITEMS with the compare function 0x41ae30
  void fill();
  void accept();

  const DefinitionDB *defs_;
  Scen::IDList selected_;
  int sort_column_, sort_dir_ = 1;
  std::vector<const Def *> order_;
  std::unique_ptr<ui::ImageList> images_;
  ui::ListView *list_;
};
