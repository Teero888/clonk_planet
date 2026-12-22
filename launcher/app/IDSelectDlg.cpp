#include "IDSelectDlg.h"

#include "DefinitionDB.h"
#include "ImageList.h"
#include "Launcher.h"
#include "ListView.h"
#include "Res.h"
#include "TextDoc.h"

#include <algorithm>

using namespace ui;

IDSelectDlg::IDSelectDlg(Window *owner, uint32_t category, const std::string &caption, const DefinitionDB *defs)
    : ClonkDialog(3003, owner), defs_(defs) {
  // view mode and sort column from the profile (UnitSelectDlg)
  sort_column_ = launcher::cfgInt("UnitSelectDlg\\SortColumn", 0);
  // 0x41aec0
  setTitle(res::str(50511) + ": " + caption);
  button(IDOK)->setText(res::str(50026));
  button(IDCANCEL)->setText(res::str(50006));
  item(IDC_VIEW)->setText(res::str(50361));
  button(IDC_DETAILS)->setText(res::str(50158));
  button(IDC_SYMBOLS)->setText(res::str(50338));

  list_ = item<ListView>(IDC_LIST);
  list_->setFont(res::feFont());
  list_->setStyle(list_->style() & ~LVS_SORTASCENDING); // sorted here, by lstrcmpi
  images_ = std::make_unique<ImageList>(32, 32);
  for (int i = 0; i < defs_->size(); ++i)
    images_->add(defs_->at(i).picture);
  list_->setImageList(images_.get(), images_.get());
  for (int id : {50241, 50352, 50157})
    list_->addColumn(res::str(id));
  for (int i = 0; const Def *d = defs_->get(i, category); ++i)
    order_.push_back(d);
  // LVS_SORTASCENDING: the items are inserted sorted by their text
  std::stable_sort(order_.begin(), order_.end(), [](const Def *a, const Def *b) { return wordCompare(a->name, b->name) < 0; });
  sort();
  setViewMode(launcher::cfgInt("UnitSelectDlg\\m_ViewMode", 0));

  list_->onDoubleClick = [this](int) {
    // 0x41aca0 (NM_DBLCLK)
    if (list_->firstSelected() >= 0)
      accept();
  };
  list_->onColumnClick = [this](int column) {
    // 0x41adf0 (LVN_COLUMNCLICK): toggles the direction, sorts by the column
    sort_dir_ = -sort_dir_;
    sort_column_ = column;
    launcher::setCfg("UnitSelectDlg\\SortColumn", std::to_string(column));
    sort();
  };
  button(IDC_SYMBOLS)->onClick = [this] { setViewMode(0); };
  button(IDC_DETAILS)->onClick = [this] { setViewMode(1); };
  onOk = [this] { accept(); };
  setFocusWidget(list_);
}

IDSelectDlg::~IDSelectDlg() = default;

void IDSelectDlg::sort() {
  // 0x41ae30: name (case insensitive), value (higher first), description unsorted
  std::stable_sort(order_.begin(), order_.end(), [this](const Def *a, const Def *b) {
    if (sort_column_ == 0)
      return wordCompare(a->name, b->name) * sort_dir_ < 0;
    if (sort_column_ == 1)
      return (sort_dir_ > 0 ? a->value > b->value : a->value < b->value);
    return false;
  });
  fill();
}

void IDSelectDlg::fill() {
  std::vector<const Def *> selection;
  for (int i : list_->selection())
    selection.push_back((const Def *)list_->itemData(i));
  list_->deleteAll();
  for (const Def *d : order_) {
    const int i = list_->insertItem(-1, {d->name, std::to_string(d->value), d->desc}, defs_->indexOf(d->id), (intptr_t)d);
    if (std::find(selection.begin(), selection.end(), d) != selection.end())
      list_->setSelected(i, true);
  }
  for (int c = 0; c < 3; ++c)
    list_->autoSizeColumn(c); // LVSCW_AUTOSIZE_USEHEADER
}

void IDSelectDlg::setViewMode(int mode) {
  mode = mode == 1;
  launcher::setCfg("UnitSelectDlg\\m_ViewMode", std::to_string(mode));
  button(IDC_SYMBOLS)->setChecked(mode == 0);
  button(IDC_DETAILS)->setChecked(mode == 1);
  list_->setStyle((list_->style() & ~LVS_TYPEMASK) | (mode ? LVS_REPORT : LVS_ICON));
}

void IDSelectDlg::accept() {
  // 0x41ac50: every selected object once
  for (int i : list_->selection())
    selected_.increaseIDCount(((const Def *)list_->itemData(i))->id, true);
  endModal(IDOK);
}
