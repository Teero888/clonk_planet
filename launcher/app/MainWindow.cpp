#include "MainWindow.h"

#include "About.h"
#include "Help.h"
#include "Music.h"
#include "Registration.h"

#include "OptionsDialog.h"
#include "Launcher.h"
#include "Res.h"
#include "Skin.h"
#include "TextDoc.h"

#include "Menu.h"
#include "Network.h"
#include "Sound.h"

#include <algorithm>
#include <functional>

using namespace ui;

namespace {

// the transparent color of the launcher's bitmaps
constexpr Color MAGENTA = 0xFFFF00FF;

// the definition pack that is always activated
const char *const OBJECTS = "Objects.c4d";

std::string trimmedText(const std::vector<uint8_t> &d) { return trimmed(std::string(d.begin(), d.end())); }

std::string replaceFirst(std::string s, const std::string &what, const std::string &with) {
  const size_t i = s.find(what);
  if (i != std::string::npos)
    s.replace(i, what.size(), with);
  return s;
}

} // namespace

MainWindow::MainWindow() : Dialog(res::dialog(IDD), {6, 13}, res::sysFont(), nullptr) {
  createMenu();
  for (int id : {IDC_NEW, IDC_ACTIVATE, IDC_RENAME, IDC_DELETE, IDC_PROPERTIES, IDC_START, IDC_QUIT})
    skin::skinButton(button(id));
  for (int id : {IDC_ACTIVATE, IDC_RENAME, IDC_DELETE, IDC_PROPERTIES})
    button(id)->setEnabled(false);
  for (int id : {IDC_MODE, IDC_PLAYER, IDC_DEVELOPER, IDC_AUTHOR, IDC_STATUS})
    item(id)->setTransparent();
  applyTexts();
  // the view radio buttons only in developer mode
  for (int id : {IDC_MODE, IDC_PLAYER, IDC_DEVELOPER})
    item(id)->setVisible(launcher::developerMode());
  skin::skinCheckSounds(button(IDC_PLAYER));
  skin::skinCheckSounds(button(IDC_DEVELOPER));
  button(IDC_PLAYER)->onClick = [this] { setDeveloperView(false); };
  button(IDC_DEVELOPER)->onClick = [this] { setDeveloperView(true); };
  setStatus(res::str(50369)); // "Welcome to Clonk Planet."
  status_timer_ = App::startTimer(3000, [this] { statusTick(); });
  button(IDC_ACTIVATE)->onClick = [this] { onActivate(); };
  // ExplorerDlg::OnHelp (0x415570); without a control the contents
  onHelp = [this] {
    if (!help::contextHelp(this))
      help::showContents(this);
    return true;
  };
  onClosed = [] { help::quit(); };
  button(IDC_START)->onClick = [this] { startGame(); };
  button(IDC_QUIT)->onClick = [this] { requestClose(); };
  // the network symbol: 0x412e10 plays clip 6001 (network inactive) with ACM_PLAY(-1, 0, -1)
  if (auto *anim = item<Animate>(IDC_ANIMATION)) {
    anim->open(res::animation(6001));
    anim->play(true);
    // OnLButtonUp / OnRButtonUp of the dialog over the symbol
    anim->onClick = [this, anim](MouseButton b, Point p) { networkSymbolClicked(b, anim->mapToWindow(p)); };
  }

  // the description (RICHEDIT, read only)
  desc_ = dynamic_cast<RichEdit *>(item(IDC_DESC));
  if (desc_) {
    CharFormat f;
    f.face = res::SYS_FACE;
    f.size = 16;
    desc_->setDefaultFormat(f);
  }

  // the tree (ExplorerTree)
  tree_ = dynamic_cast<TreeView *>(item(IDC_TREE));
  icons_ = std::make_unique<ImageList>(16, 16);
  icons_->addMasked(res::bitmap(BMP_TREE_ICONS), MAGENTA);
  icon_count_ = icons_->count();
  states_ = std::make_unique<ImageList>(16, 16);
  states_->addMasked(res::bitmap(BMP_TREE_STATES), MAGENTA);
  if (tree_) {
    tree_->onDeleteItem = [](TreeItem *it) { delete reinterpret_cast<ExplorerItem *>(it->data()); };
    tree_->onItemExpanding = [this](TreeItem *it, bool expand) {
      if (expand)
        loadChildren(it);
      return false;
    };
    tree_->onItemExpanded = [this](TreeItem *it, bool expanded) {
      // open and closed folder symbols (custom icons have only one)
      ExplorerItem *e = explorerItem(it);
      if (e && e->custom_icon.empty()) {
        const int icon = expanded ? e->icon_open : e->icon;
        tree_->setItemImage(it, icon, icon);
      }
    };
    tree_->onSelChanged = [this](TreeItem *, TreeItem *now, int) {
      ExplorerItem *e = explorerItem(now);
      updatePackageLocks(e);
      showItemInfo(e);
    };
    tree_->onClick = [this](const TreeView::Hit &h) {
      // a click on the check box (de)activates the item (TVHT_ONITEMSTATEICON)
      if (h.item && (h.flags & TVHT_ONITEMSTATEICON)) {
        ExplorerItem *e = explorerItem(h.item);
        if (e && e->activatable && !(e->type == T_Definition && definitions_locked_))
          toggleActivated(h.item);
      }
      return false;
    };
  }
  // 0x412e10: the initial size is the minimum and the player view's size
  initial_size_ = layout_size_ = geometry().size();
  developer_view_ = launcher::developerMode() && launcher::cfg("Explorer\\Mode", "0") == "1";
  button(IDC_PLAYER)->setChecked(!developer_view_);
  button(IDC_DEVELOPER)->setChecked(developer_view_);
  applyWindowMode();
  applyViewMode();
  applyRegistration();
  initActions();
  // 0x412350: Objects.c4d is always activated, most scenarios need it without saying so
  if (std::vector<std::string> list = launcher::splitList(launcher::cfg("Explorer\\Definitions"));
      !isModule(list, OBJECTS) && fileExists(joinPath(launcher::dataDir(), OBJECTS))) {
    list.push_back(OBJECTS);
    launcher::setCfg("Explorer\\Definitions", launcher::joinList(list));
    launcher::saveConfig();
  }
  refreshTree();
}

void MainWindow::applyRegistration() {
  // C4Application: C4Group_SetMaker
  const bool registered = launcher::registered();
  setTitle("Clonk Planet" + (registered ? std::string() : res::str(50349))); // " - NOT REGISTERED"
  GroupEdit::setMaker(toAnsi(registered ? launcher::cfg("General\\Name") : res::str(51603)));
}

void MainWindow::applyTexts() {
  // the texts of the language, the frontend font of the size
  for (int id : {IDC_NEW, IDC_ACTIVATE, IDC_RENAME, IDC_DELETE, IDC_PROPERTIES, IDC_START, IDC_QUIT}) {
    button(id)->setFont(res::feFont());
    button(id)->setText(res::controlText(IDD, id));
  }
  for (int id : {IDC_MODE, IDC_PLAYER, IDC_DEVELOPER, IDC_AUTHOR, IDC_STATUS})
    item(id)->setFont(res::feFont());
  item(IDC_MODE)->setText(res::controlText(IDD, IDC_MODE));
  item(IDC_PLAYER)->setText(res::str(50263));
  item(IDC_DEVELOPER)->setText(res::str(50159));
  createMenu();
}

void MainWindow::createMenu() {
  // the menu bar's popups by position, their items by command (ModifyMenu)
  static const int popup_text[] = {51007, 51004};
  static const std::pair<int, int> item_text[] = {{IDM_OPTIONS, 51008}, {IDM_REGISTRATION, 51009}, {IDM_CONTENTS, 51001},
                                                  {IDM_CREDITS, 51002}, {IDM_WEBSITE, 51010},      {IDM_ABOUT, 51000}};
  std::vector<MenuItem> menus;
  const ui::Json &res_menu = res::menu();
  for (size_t i = 0; i < res_menu.size(); i++) {
    MenuItem popup;
    if (i < std::size(popup_text))
      popup.text = res::str(popup_text[i]);
    for (const ui::Json &it : res_menu[i]["items"].items()) {
      MenuItem item;
      item.id = it["id"].toInt();
      item.separator = item.id == 0;
      for (auto [id, text] : item_text)
        if (id == item.id)
          item.text = res::str(text);
      popup.items.push_back(item);
    }
    menus.push_back(popup);
  }
  auto *bar = new MenuBar(std::move(menus), res::menuFont());
  bar->onCommand = [this](int id) { menuCommand(id); };
  setMenuBar(bar);
}

void MainWindow::menuCommand(int id) {
  switch (id) {
  case IDM_WEBSITE:
    // ExplorerDlg::On4003: ShellExecute of string 52000
    App::openUrl(res::str(52000));
    break;
  case IDM_OPTIONS:
    showOptions(false);
    break;
  case IDM_ABOUT:
    showAbout(this);
    break;
  case IDM_CREDITS:
    showCredits(this);
    break;
  case IDM_CONTENTS:
    help::showContents(this);
    break;
  case IDM_REGISTRATION:
    if (registration::runDialog(this)) {
      // the title, the access to the properties and the tree change
      applyRegistration();
      refreshTree();
    }
    break;
  }
}

void MainWindow::applyWindowMode() {
  // 0x414ce0: the player view has the initial size and a fixed frame; the developer view gets a
  // sizing frame (and minimize and maximize buttons) at the same window rectangle or the saved
  // placement. The sizing frame is a pixel wider on every side, so the client area is two pixels
  // smaller (DeveloperView.png: 576 x 391), which is also the minimum (WM_GETMINMAXINFO keeps the
  // initial window size).
  if (!developer_view_) {
    setResizable(false);
    setMinimumClientSize({});
    setClientSize(initial_size_);
    return;
  }
  const Size min(initial_size_.w - 2, initial_size_.h - 2);
  Size size = min;
  // 0x436380: Explorer\Window "x,y,w,h", here the window position and the client size
  const std::vector<std::string> v = splitString(launcher::cfg("Explorer\\Window", ""), ',');
  if (v.size() == 4) {
    size = Size(std::max(min.w, toInt(v[2])), std::max(min.h, toInt(v[3])));
    if (isOpen())
      setScreenPos(Point(toInt(v[0]), toInt(v[1])));
    else
      saved_pos_ = Point(toInt(v[0]), toInt(v[1])), has_saved_pos_ = true;
  }
  setResizable(true);
  setMinimumClientSize(min);
  setClientSize(size);
}

void MainWindow::saveWindowPlacement() {
  // 0x4362a0 when leaving the developer view
  const Point p = isOpen() ? screenPos() : Point(0, 0);
  launcher::setCfg("Explorer\\Window", std::to_string(p.x) + "," + std::to_string(p.y) + "," + std::to_string(width()) + "," +
                                           std::to_string(height()));
}

void MainWindow::resized() {
  Dialog::resized();
  const Size now = geometry().size();
  if (layout_size_.w <= 0 || now == layout_size_)
    return;
  // WM_SIZE (0x415c60 -> 0x415cb0): the controls follow the right (8) and bottom (2) edges or
  // stretch with the width (0x20) and height (0x80), by the change since the last size
  static const struct {
    int id, flags;
  } anchors[] = {
      {2290, 0x30}, {IDC_TREE, 0xa0}, {IDC_DESC_FULL, 0x88}, {IDC_DESC_BELOW, 0x88}, {2186, 8}, {IDC_AUTHOR, 10},
      {IDC_PREVIEW, 8}, {IDC_DESC, 0x88}, {IDC_NEW, 8}, {IDC_ACTIVATE, 8}, {IDC_DELETE, 8}, {IDC_RENAME, 8},
      {IDC_PROPERTIES, 8}, {IDC_START, 10}, {IDC_QUIT, 10}, {IDC_MODE, 8}, {IDC_PLAYER, 8}, {IDC_DEVELOPER, 8},
      {IDC_ANIMATION, 6}, {IDC_STATUS, 0x26},
  };
  const int dw = now.w - layout_size_.w, dh = now.h - layout_size_.h;
  for (const auto &a : anchors) {
    Control *c = item(a.id);
    if (!c)
      continue;
    // 0x415ec0
    const Rect r = c->geometry();
    int x = r.left, y = r.top, w = r.width(), h = r.height();
    if (a.flags & 8)
      x += dw;
    if (a.flags & 2)
      y += dh;
    if (a.flags & 0x10) {
      w += x - r.left;
      x = r.left;
    }
    if (a.flags & 0x20)
      w = r.width() - (x - r.left) + dw;
    if (a.flags & 0x80)
      h = r.height() - (y - r.top) + dh;
    c->setGeometry(Rect::xywh(x, y, w, h));
  }
  layout_size_ = now;
  update();
}

MainWindow::~MainWindow() {
  help::quit();
  App::stopTimer(status_timer_);
  App::stopTimer(edit_timer_);
  // ExplorerDlg::OnClose: the Network folder goes (no more calls into the window)
  if (net_) {
    net_->onStatus = nullptr;
    net_->onAnimation = nullptr;
    net_->onFolderChanged = nullptr;
    net_->shutdown();
  }
  if (developer_view_) {
    saveWindowPlacement();
    launcher::saveConfig();
  }
  // the items' data is deleted by the tree's delete notifications
  if (tree_)
    tree_->deleteAll();
}

void MainWindow::startNetwork() {
  if (net_)
    return;
  net_ = std::make_unique<Network>();
  net_->onStatus = [this](const std::string &text) { setStatus(text); };
  // ExplorerDlg::OnUserMsg2: the clip of the planet symbol, always looped
  net_->onAnimation = [this](int avi) {
    if (auto *anim = item<Animate>(IDC_ANIMATION)) {
      anim->open(res::animation(avi));
      anim->play(true);
    }
  };
  net_->onFolderChanged = [this] { refreshTree(); };
  net_->init();
}

void MainWindow::networkSymbolClicked(MouseButton button, Point pos) {
  if (!net_)
    return;
  if (button == MouseButton::Left) {
    toggleNetwork();
    return;
  }
  if (button != MouseButton::Right)
    return;
  // 0x415ac0: TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY) at the click
  std::vector<MenuItem> items(3);
  items[0].text = res::str(net_->isActive() ? 50010 : 50002); // "Deactivate network" / "Activate network"
  items[0].id = 1;
  items[1].separator = true;
  items[2].text = res::str(50029); // "Properties"
  items[2].id = 2;
  PopupMenu::track(this, pos, std::move(items), res::menuFont(), [this](int id) {
    if (id == 1)
      toggleNetwork();
    else if (id == 2)
      showOptions(true);
  });
}

void MainWindow::showOptions(bool network_page) {
  // ExplorerDlg::On4005 (0x4142c0): the network pauses while the sheet is open (0x41e540,
  // 0x41e530); the Properties of the planet symbol open it on the network page
  if (net_)
    net_->pause();
  OptionsDialog dlg(this, network_page);
  if (dlg.exec() == IDOK) {
    launcher::saveConfig();
    // the language, the font size and the developer mode may have changed
    res::setLanguage(launcher::language());
    res::setFrontendFontSize(launcher::cfgInt("General\\FEFontSize", 9));
    applyTexts();
    music::update();
    const bool dev = launcher::developerMode();
    for (int id : {IDC_MODE, IDC_PLAYER, IDC_DEVELOPER})
      item(id)->setVisible(dev);
    if (!dev && developer_view_)
      setDeveloperView(false);
    applyViewMode();
    if (net_)
      net_->init();
    refreshTree();
  }
  if (net_)
    net_->resume();
}

void MainWindow::toggleNetwork() {
  // 0x415a00: CSoundResource::Play, Network\Active flipped, NetworkInit
  sound::playWave(7002);
  net_->toggle();
  launcher::saveConfig();
}

void MainWindow::setStatus(const std::string &text) {
  item(IDC_STATUS)->setText(" " + text);
  status_old_ = false;
}

void MainWindow::statusTick() {
  if (status_old_)
    setStatus("");
  status_old_ = true;
}

void MainWindow::paint(Canvas &c) {
  skin::paintMarble(c, rect());
  // SetStatus (0x414a50) paints the marble once more through a CClientDC of the status line, the
  // size of the dialog from the status line's client origin. Statics have CS_PARENTDC, so this
  // reaches past the status line over the dialog to the right and below it (the status line
  // itself is clipped out): every screenshot has that marble there.
  if (Control *status = item(IDC_STATUS); status && status->isVisible()) {
    const Rect sw = status->geometry();
    const Point org(sw.left + status->clientRect().left, sw.top + status->clientRect().top);
    const Rect area(org.x, org.y, org.x + width(), org.y + height());
    const Image &marble = res::bitmap(skin::BMP_MARBLE);
    // the area less the status line's window: the parts to its right and below it
    const Rect right(std::max(area.left, sw.right), area.top, area.right, area.bottom);
    const Rect below(area.left, std::max(area.top, sw.bottom), std::min(area.right, sw.right), area.bottom);
    for (const Rect &r : {right, below})
      if (!r.intersected(rect()).empty())
        c.tile(marble, r.intersected(rect()), org);
  }
  paintPicture(c);
}

void MainWindow::paintPicture(Canvas &c) {
  Control *frame = item(IDC_PREVIEW);
  if (picture_.empty() || !frame || !frame->isVisible())
    return;
  Rect r = frame->geometry();
  if (!picture_transparent_) {
    // stretched over the frame (StretchDIBits, COLORONCOLOR)
    c.stretch(picture_, r);
    return;
  }
  // object graphics: inside a margin, keeping the aspect ratio, centered, with a gray shadow
  r = Rect(r.left + 20, r.top + 10, r.right - 20, r.bottom - 10);
  const int sw = picture_.width(), sh = picture_.height();
  int w = r.width(), h = r.height();
  if (sh < sw) {
    h = w * sh / sw;
    if (h > r.height()) {
      h = r.height();
      w = h * sw / sh;
    }
  } else {
    w = h * sw / sh;
    if (w > r.width()) {
      w = r.width();
      h = w * sh / sw;
    }
  }
  const Rect dst = Rect::xywh(r.left + (r.width() - w) / 2, r.top + (r.height() - h) / 2, w, h);
  Image shadow = picture_;
  for (int y = 0; y < shadow.height(); ++y)
    for (Color *p = shadow.row(y), *e = p + shadow.width(); p != e; ++p)
      if (alpha(*p))
        *p = rgb(128, 128, 128);
  c.stretch(shadow, dst.offset(3, 3));
  c.stretch(picture_, dst);
}

ExplorerContext MainWindow::context() const {
  ExplorerContext ctx;
  ctx.data_dir = launcher::dataDir();
  ctx.developer_view = developer_view_;
  ctx.registered = launcher::registered();
  ctx.language = launcher::language();
  ctx.participants = launcher::splitList(launcher::cfg("Explorer\\Participants"));
  ctx.definitions = launcher::splitList(launcher::cfg("Explorer\\Definitions"));
  return ctx;
}

ExplorerItem *MainWindow::explorerItem(const TreeItem *item) const {
  return item ? reinterpret_cast<ExplorerItem *>(item->data()) : nullptr;
}

ExplorerItem *MainWindow::selectedItem() const { return tree_ ? explorerItem(tree_->selected()) : nullptr; }

void MainWindow::applyViewMode() {
  if (!tree_)
    return;
  // player view: no lines and buttons, the frontend font; developer view: the system font
  const uint32_t lines = TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT;
  tree_->setStyle(developer_view_ ? tree_->style() | lines : tree_->style() & ~lines);
  tree_->setFont(developer_view_ ? res::sysFont() : res::feFont());
  tree_->setBoldFont(developer_view_ ? res::sysFont(true) : res::feFont(true));
  tree_->setImageList(icons_.get());
  tree_->setStateImageList(states_.get());
}

void MainWindow::setDeveloperView(bool developer) {
  // 0x414ce0: the developer view needs developer mode
  if (!launcher::developerMode())
    developer = false;
  button(IDC_PLAYER)->setChecked(!developer);
  button(IDC_DEVELOPER)->setChecked(developer);
  if (developer_view_ == developer)
    return;
  if (developer_view_)
    saveWindowPlacement();
  developer_view_ = developer;
  launcher::setCfg("Explorer\\Mode", developer ? "1" : "0");
  launcher::saveConfig();
  applyWindowMode();
  applyViewMode();
  tree_->deleteAll();
  refreshTree();
  // 0x430b30: the first item is selected
  if (!tree_->roots().empty())
    tree_->select(tree_->roots().front().get());
}

int MainWindow::stateImage(const ExplorerItem &e) const {
  if (!e.activatable)
    return 0;
  switch (e.type) {
  case T_Player: return e.activated ? 1 : 2;
  case T_Definition:
    if (definitions_locked_)
      return isModule(required_definitions_, e.filename) ? 7 : 8;
    return e.activated ? 1 : 2;
  case T_CrewMember: return e.activated ? 3 : 4;
  default: return 0;
  }
}

void MainWindow::updateStateImage(TreeItem *item) {
  if (ExplorerItem *e = explorerItem(item))
    tree_->setStateImage(item, stateImage(*e));
}

TreeItem *MainWindow::insertItem(TreeItem *parent, std::unique_ptr<ExplorerItem> e) {
  // position among the loaded siblings (ExplorerTree::FindInsertPos)
  std::vector<const ExplorerItem *> siblings;
  int dummies = 0;
  for (const auto &s : tree_->childrenOf(parent)) {
    if (const ExplorerItem *se = explorerItem(s.get()))
      siblings.push_back(se);
    else
      ++dummies;
  }
  const int index = (int)explorerInsertPos(siblings, *e) + dummies;
  if (!e->custom_icon.empty()) {
    Image icon = e->custom_icon;
    if (icon.width() != 16 || icon.height() != 16)
      icon = icon.copy(Rect::xywh(0, 0, 16, 16));
    const int i = icons_->addMasked(icon, MAGENTA);
    if (i >= 0)
      e->icon = e->icon_open = i;
  }
  ExplorerItem *raw = e.release();
  TreeItem *item = tree_->insertItem(parent, index, raw->title, raw->icon, raw->icon, reinterpret_cast<uintptr_t>(raw));
  tree_->setStateImage(item, stateImage(*raw));
  // scenario folders are bold in the player view
  if (!developer_view_ && raw->type == T_ScenarioFolder)
    tree_->setBold(item, true);
  // groups get a placeholder until they are expanded
  if (explorerType(raw->type).group)
    tree_->insertItem(item, -1, "Empty");
  return item;
}

void MainWindow::loadChildren(TreeItem *item) {
  ExplorerItem *e = explorerItem(item);
  if (!e)
    return;
  const auto &children = tree_->childrenOf(item);
  if (children.size() != 1 || explorerItem(children.front().get()) || children.front()->text() != "Empty")
    return; // loaded
  tree_->deleteItem(children.front().get());
  for (ExplorerItem &c : listExplorerItems(e->path, context()))
    insertItem(item, std::make_unique<ExplorerItem>(std::move(c)));
}

void MainWindow::refreshTree() {
  if (!tree_)
    return;
  refresh_pending_ = tree_->editing();
  if (refresh_pending_)
    return; // after the editing
  // remember the selection and the expanded groups
  ItemPath selected;
  if (ExplorerItem *s = selectedItem())
    selected = s->path;
  std::vector<ItemPath> expanded;
  std::function<void(const TreeItem *)> collect = [&](const TreeItem *parent) {
    for (const auto &c : tree_->childrenOf(parent)) {
      if (c->expanded())
        if (ExplorerItem *e = explorerItem(c.get()))
          expanded.push_back(e->path);
      collect(c.get());
    }
  };
  collect(nullptr);

  tree_->deleteAll();
  // custom icons are added again
  while (icons_->count() > icon_count_)
    icons_->remove(icons_->count() - 1);
  for (ExplorerItem &e : listExplorerItems(ItemPath(launcher::dataDir()), context()))
    insertItem(nullptr, std::make_unique<ExplorerItem>(std::move(e)));

  for (const ItemPath &p : expanded)
    if (TreeItem *it = findItem(p))
      tree_->expand(it, TVE_EXPAND);
  // no selection after a refresh (AfterEnablingDeveloperModeAndClosingOptions.png); the tree
  // selects its first item when it gets the focus
  TreeItem *sel = selected.isEmpty() ? nullptr : findItem(selected);
  if (sel)
    tree_->select(sel);
  else
    showItemInfo(nullptr);
}

TreeItem *MainWindow::findItem(const ItemPath &path) {
  const std::string target = path.toString();
  std::function<TreeItem *(TreeItem *)> find = [&](TreeItem *parent) -> TreeItem * {
    for (const auto &c : tree_->childrenOf(parent)) {
      ExplorerItem *e = explorerItem(c.get());
      if (!e)
        continue;
      if (e->path == path)
        return c.get();
      const std::string mine = e->path.toString() + "/";
      if (target.compare(0, mine.size(), mine) == 0) {
        loadChildren(c.get());
        return find(c.get());
      }
    }
    return nullptr;
  };
  return find(nullptr);
}

void MainWindow::showItemInfo(ExplorerItem *item) {
  // author line: the group's maker, or Author.txt of the groups made by the publishers
  std::string author;
  if (item && !item->maker.empty()) {
    author = item->maker;
    std::vector<std::string> publishers;
    for (const std::string &m : splitString(res::str(51600), ';'))
      publishers.push_back(m);
    if (isModule(publishers, item->maker)) {
      C4Group grp;
      if (GroupEdit::open(item->path, grp)) {
        const auto a = grp.getFile("Author.txt");
        if (!a.empty())
          author = fromWindows1252(trimmedText(a));
      }
    }
  }
  Dialog::item(IDC_AUTHOR)->setText(author.empty() ? std::string() : replaceFirst(res::str(50109), "%s", author));

  // picture and description: the description goes below the picture, or takes the whole area
  ExplorerInfo info;
  if (item)
    info = loadExplorerInfo(*item, context());
  picture_ = info.picture;
  picture_transparent_ = info.transparent;
  const bool has_picture = !picture_.empty();
  Dialog::item(IDC_PREVIEW)->setVisible(has_picture);
  if (desc_) {
    // the placement statics' current rectangles (they move with the window size)
    desc_->setGeometry(Dialog::item(has_picture ? IDC_DESC_BELOW : IDC_DESC_FULL)->geometry());
    // 0x4133f0: streamed in as RTF, then every character in MS Sans Serif, or the frontend face
    desc_->setRtf(info.rtf);
    desc_->setFaceForAll(info.frontend_font ? res::FE_FACE : res::SYS_FACE);
  }
  update();

  button(IDC_NEW)->setEnabled(true);
  if (!item) {
    for (int id : {IDC_ACTIVATE, IDC_RENAME, IDC_DELETE, IDC_PROPERTIES})
      button(id)->setEnabled(false);
    button(IDC_ACTIVATE)->setText(res::str(50001));
    button(IDC_START)->setText(res::str(50033));
    return;
  }
  const bool locked = item->type == T_Definition && definitions_locked_;
  button(IDC_ACTIVATE)->setText(res::str(item->activated ? 50009 : 50001)); // Deactivate / Activate
  button(IDC_ACTIVATE)->setEnabled(item->activatable && !locked);
  button(IDC_RENAME)->setEnabled(true);
  button(IDC_DELETE)->setEnabled(true);
  button(IDC_PROPERTIES)->setEnabled(item->has_properties);
  button(IDC_START)->setText(res::str(isNetworkReference(item) ? 50021 : 50033)); // Join / Start
}

void MainWindow::updatePackageLocks(ExplorerItem *selected) {
  bool lock = false;
  std::vector<std::string> required;
  if (selected && selected->type == T_Scenario) {
    C4Group grp;
    if (GroupEdit::open(selected->path, grp)) {
      TextDoc s(grp.getFile("Scenario.txt"));
      if (s.getInt("Definitions", "LocalOnly"))
        lock = true;
      for (int i = 1; i <= 10; ++i) {
        std::string d = s.get("Definitions", "Definition" + std::to_string(i));
        if (d.empty())
          continue;
        std::replace(d.begin(), d.end(), '\\', '/');
        const size_t slash = d.rfind('/');
        required.push_back(slash == std::string::npos ? d : d.substr(slash + 1));
        lock = true;
      }
    }
  }
  if (lock == definitions_locked_ && required == required_definitions_)
    return;
  definitions_locked_ = lock;
  required_definitions_ = required;
  for (const auto &r : tree_->roots())
    if (ExplorerItem *e = explorerItem(r.get()); e && e->type == T_Definition && e->activatable)
      updateStateImage(r.get());
}

void MainWindow::setActivated(TreeItem *item, bool activated) {
  ExplorerItem *e = explorerItem(item);
  if (!e)
    return;
  if (e->type == T_CrewMember) {
    // the participation of a crew member is stored in its ObjectInfo.txt
    const ItemPath info = e->path.child("ObjectInfo.txt");
    std::vector<uint8_t> d;
    if (!GroupEdit::readItem(info, d))
      return;
    TextDoc doc(d);
    doc.set("ObjectInfo", "Participation", activated ? "1" : "0");
    if (!GroupEdit::writeFile(e->path, "ObjectInfo.txt", doc.toBytes()))
      return;
  } else {
    const std::string key = e->type == T_Player ? "Explorer\\Participants" : "Explorer\\Definitions";
    std::vector<std::string> list = launcher::splitList(launcher::cfg(key));
    list.erase(std::remove_if(list.begin(), list.end(), [&](const std::string &m) { return equalsNoCase(m, e->filename); }),
               list.end());
    if (activated)
      list.push_back(e->filename);
    launcher::setCfg(key, launcher::joinList(list));
    launcher::saveConfig();
  }
  e->activated = activated;
  updateStateImage(item);
  if (selectedItem() == e)
    button(IDC_ACTIVATE)->setText(res::str(activated ? 50009 : 50001));
}

void MainWindow::toggleActivated(TreeItem *item) {
  const ExplorerItem *e = explorerItem(item);
  if (e && e->type == T_Definition && e->activated && equalsNoCase(e->filename, OBJECTS)) {
    // "This object must be activated at all times." (after the tree has handled the click)
    App::post([this, alive = std::weak_ptr<int>(alive_)] {
      if (!alive.expired())
        clonkMessage(this, res::str(51111));
    });
    return;
  }
  if (e)
    setActivated(item, !e->activated);
}

void MainWindow::onActivate() {
  TreeItem *it = tree_ ? tree_->selected() : nullptr;
  ExplorerItem *e = explorerItem(it);
  if (!e || !e->activatable || (e->type == T_Definition && definitions_locked_))
    return;
  toggleActivated(it);
}
