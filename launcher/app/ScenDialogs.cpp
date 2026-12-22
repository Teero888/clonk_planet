#include "ScenDialogs.h"

#include "Launcher.h"
#include "ListView.h"
#include "MainWindow.h"
#include "Res.h"
#include "ScenPages.h"
#include "Skin.h"
#include "TabControl.h"
#include "TextDoc.h"

using namespace ui;

namespace {

constexpr int SOUND_TAB = 7009; // 0x1b61

void status(Window *owner, int str_id) {
  for (Window *w = owner; w; w = w->owner())
    if (auto *m = dynamic_cast<MainWindow *>(w))
      m->setStatus(res::str(str_id));
}

bool readCore(const ItemPath &path, Scen::Core &core, std::string *maker = nullptr) {
  C4Group grp;
  if (!GroupEdit::open(path, grp) || !grp.hasEntry("Scenario.txt"))
    return false;
  core.load(TextDoc(grp.getFile("Scenario.txt")));
  if (maker)
    *maker = grp.getMaker();
  return true;
}

bool writeCore(const ItemPath &path, const Scen::Core &core) {
  // 0x40d160: Scenario.txt with the decompiled core
  TextDoc doc(GroupEdit::readFile(path, "Scenario.txt"));
  core.save(doc);
  return GroupEdit::writeFile(path, "Scenario.txt", doc.toBytes());
}

// 0x430210: the item or any enclosing group carries the original flag
bool scenarioIsOriginal(const ItemPath &item_in) {
  const ItemPath item = item_in.normalized();
  ItemPath p(item.disk);
  for (size_t i = 0; i <= item.subs.size(); ++i) {
    if (i > 0)
      p = p.child(item.subs[i - 1]);
    C4Group grp;
    if (!GroupEdit::isDirectory(p) && GroupEdit::open(p, grp) && grp.isOriginal())
      return true;
  }
  return false;
}

} // namespace

// ======================================================================================= properties

ScenarioPropertiesDialog::ScenarioPropertiesDialog(Window *owner) : ClonkDialog(3027, owner) {
  // OnErasebkgnd: the dark marble (bitmap 1020)
  setBackground(skin::BMP_MARBLE_DARK);
  tabs_ = item<TabControl>(IDC_TABS);
  // the tab texts and the page of each tab (lParam)
  tabs_->addItem(res::str(50508), -1, 0);
  tabs_->addItem(res::str(50522), -1, 1);
  tabs_->addItem(res::str(50513), -1, 2);
  tabs_->addItem(res::str(50506), -1, 4);
  tabs_->addItem(res::str(50528), -1, 3);
  tabs_->onSelChange = [this] {
    Scen::playSound(SOUND_TAB);
    showPage(tabs_->curSel());
  };
  button(IDOK)->setText(res::str(50026));
  button(IDCANCEL)->setText(res::str(50006));
  onOk = [this] { accept(); };
  setFocusWidget(tabs_);
}

bool ScenarioPropertiesDialog::load(const ItemPath &scenario, const std::string &title) {
  // 0x428570
  path_ = scenario;
  original_ = scenarioIsOriginal(scenario);
  title_ = title;
  ctx_.scenario = scenario;
  if (!readCore(scenario, core_, &maker_))
    return false;
  status(owner(), 51804); // "Loading objects definitions..."
  if (ctx_.defs.loadForScenario(scenario, core_) == 0)
    clonkMessage(owner(), res::str(51114)); // "No object definitions available!"
  // C4Group::OpenAsFolder: unpacked groups have the maker "Open directory"
  if (GroupEdit::isDirectory(scenario.normalized()))
    maker_ = "Open directory";
  status(owner(), 51805); // "Loading map..."
  auto *landscape = new ScenPageLandscape(&ctx_, this);
  pages_ = {new ScenPageGame(&ctx_, this), new ScenPageEquipment(&ctx_, this), landscape, new ScenPageWeather(&ctx_, this),
            new ScenPageEnvironment(&ctx_, this)};
  // the display rectangle of the tab control, widened by 2 to the left, right and bottom (0x428b20)
  const Rect t = tabs_->geometry();
  const Rect page(t.left + 2, t.top + tabs_->paneTop() + 2, t.right - 2, t.bottom - 2);
  for (ScenPage *p : pages_) {
    p->setGeometry(page);
    p->load(core_);
    p->hide();
  }
  if (landscape->materialsMissing())
    clonkMessage(owner(), res::str(51116));
  // the tab order: the tabs, the page, OK and Cancel
  button(IDOK)->raise();
  button(IDCANCEL)->raise();
  setTitle(res::str(50525) + " - " + title_);
  showPage(0);
  return true;
}

void ScenarioPropertiesDialog::showPage(int tab) {
  // 0x428b20
  tabs_->setCurSel(tab);
  for (int i = 0; i < (int)pages_.size(); ++i)
    pages_[i]->setVisible(i == tabs_->item(tab).data);
  update();
}

ScenPage *ScenarioPropertiesDialog::pageOfTab(int tab) const { return pages_[tabs_->item(tab).data]; }

void ScenarioPropertiesDialog::accept() {
  if (!launcher::registered()) {
    clonkMessage(this, res::str(51122));
    return;
  }
  if (original_) {
    if (!clonkMessage(this, res::format(51130, {title_}), MsgButtons::OKCancel))
      return;
    // a free file name in the working directory: Goldmine.c4s, Goldmine2.c4s, ...
    const ItemPath dir(DefinitionDB::gameDir());
    const std::string name = path_.name();
    const size_t dot = std::min(name.rfind('.'), name.size());
    std::string target = name;
    for (int n = 2; fileExists(dir.child(target).disk) || isDirectoryPath(dir.child(target).disk); ++n)
      target = name.substr(0, dot) + std::to_string(n) + name.substr(dot);
    if (!GroupEdit::copy(path_, dir, target)) {
      clonkMessage(this, res::str(50606)); // "File modification failure."
      return;
    }
    path_ = dir.child(target);
  }
  // 0x428c40
  for (ScenPage *p : pages_)
    p->store(core_);
  endModal(IDOK);
}

bool ScenarioPropertiesDialog::save() {
  // 0x428d40
  if (!writeCore(path_, core_))
    return false;
  // scenarios of other authors lose their description and title picture
  if (equalsNoCase(maker_, "Open directory") || equalsNoCase(maker_, launcher::cfg("General\\Name")))
    return true;
  C4Group grp;
  if (GroupEdit::open(path_, grp))
    for (const C4GroupEntry &e : grp.getEntries())
      if ((startsWithNoCase(e.name, "Desc") && endsWithNoCase(e.name, ".rtf")) || (startsWithNoCase(e.name, "Title") && endsWithNoCase(e.name, ".bmp")))
        GroupEdit::remove(path_.child(e.name));
  return true;
}

// ======================================================================================= definitions

ScenarioDefinitionsDialog::ScenarioDefinitionsDialog(Window *owner) : ClonkDialog(3028, owner), states_(16, 16) {
  list_ = item<ListView>(IDC_LIST);
  states_.addMasked(res::bitmap(1016), rgb(255, 0, 255));
  list_->setStateImageList(&states_);
  list_->addColumn("", list_->clientRect().width());
  for (int id : {IDC_ACTIVATED, IDC_LOCAL, IDC_SPECIFIED})
    button(id)->onClick = [this] { updateEnable(); };
  button(IDC_USE_ACTIVATED)->onClick = [this] {
    // 0x427ab0
    list_->deleteAll();
    for (const std::string &m : DefinitionDB::activatedModules())
      addModule(m);
  };
  // 0x427490
  button(IDC_USE_ACTIVATED)->setText(res::str(50036));
  button(IDOK)->setText(res::str(50026));
  button(IDCANCEL)->setText(res::str(50006));
  item(IDC_USES)->setText(res::str(50296));
  button(IDC_ACTIVATED)->setText(res::str(50156));
  button(IDC_LOCAL)->setText(res::str(50219));
  button(IDC_SPECIFIED)->setText(res::str(50332));
  onOk = [this] { accept(); };
}

bool ScenarioDefinitionsDialog::load(const ItemPath &scenario, const std::string &title) {
  // 0x427580
  path_ = scenario;
  original_ = scenarioIsOriginal(scenario);
  title_ = title;
  if (!readCore(scenario, core_))
    return false;
  // 0x4277c0
  int mode = 0;
  for (const std::string &d : core_.definitions)
    if (!d.empty()) {
      addModule(d);
      mode = 2;
    }
  if (core_.localOnly)
    mode = 1;
  button(IDC_ACTIVATED)->setChecked(mode == 0);
  button(IDC_LOCAL)->setChecked(mode == 1);
  button(IDC_SPECIFIED)->setChecked(mode == 2);
  updateEnable();
  setTitle(res::str(50503) + " - " + title_);
  return true;
}

void ScenarioDefinitionsDialog::addModule(const std::string &module) {
  // 0x427b30: state image 7 (check) if the module exists, 6 (cross) if not
  if (module.empty())
    return;
  const ItemPath p = DefinitionDB::modulePath(module);
  C4Group grp;
  const bool exists = (fileExists(p.disk) || isDirectoryPath(p.disk)) && (p.subs.empty() || GroupEdit::open(p, grp));
  modules_.resize(list_->count());
  modules_.push_back(module);
  list_->setStateImage(list_->addItem(fromWindows1252(module)), exists ? 7 : 6);
}

int ScenarioDefinitionsDialog::mode() const { return button(IDC_LOCAL)->isChecked() ? 1 : button(IDC_SPECIFIED)->isChecked() ? 2 : 0; }

void ScenarioDefinitionsDialog::updateEnable() {
  // 0x427890
  list_->setEnabled(mode() == 2);
  button(IDC_USE_ACTIVATED)->setEnabled(mode() == 2);
}

void ScenarioDefinitionsDialog::accept() {
  if (!launcher::registered()) {
    clonkMessage(this, res::str(51122));
    return;
  }
  if (original_) {
    clonkMessage(this, res::format(51108, {title_}));
    return;
  }
  // 0x427820
  core_.localOnly = mode() == 1;
  if (mode() != 1)
    core_.definitions.fill({});
  if (mode() == 2)
    for (int i = 0; i < 10 && i < list_->count(); ++i)
      core_.definitions[i] = modules_[i].substr(0, 260);
  endModal(IDOK);
}

bool ScenarioDefinitionsDialog::save() {
  // 0x4278d0: the whole (converted) core is decompiled like in the properties dialog
  return writeCore(path_, core_);
}

// ======================================================================================= entry points

bool editScenarioProperties(Window *owner, const ItemPath &scenario, const std::string &title, ItemPath *saved_to) {
  // 0x42e210
  ScenarioPropertiesDialog dlg(owner);
  if (!dlg.load(scenario, title)) {
    clonkMessage(owner, res::str(50606)); // "File modification failure."
    return false;
  }
  if (dlg.exec() != IDOK)
    return false;
  status(owner, 51813); // "Updating scenario..."
  const bool ok = dlg.save();
  if (!ok)
    clonkMessage(owner, res::str(50615)); // "Save failure."
  if (saved_to)
    *saved_to = dlg.path();
  return ok;
}

bool editScenarioDefinitions(Window *owner, const ItemPath &scenario, const std::string &title) {
  ScenarioDefinitionsDialog dlg(owner);
  if (!dlg.load(scenario, title)) {
    clonkMessage(owner, res::str(50606));
    return false;
  }
  if (dlg.exec() != IDOK)
    return false;
  status(owner, 51813);
  const bool ok = dlg.save();
  if (!ok)
    clonkMessage(owner, res::str(50615));
  return ok;
}
