// Actions on tree items: New (0x42daf0, NewDlg), Rename (0x42c080, OnEndLabelEdit 0x42c3e0), Delete
// (0x42c0f0), copy / move / import by drag and drop (0x42f1d0), the tree's context menu (0x42fdc0)
// and keys (ExplorerTree::OnKeyDown 0x42d4a0); in developer mode external editors (0x410d10,
// 0x411180, rescan 0x410df0), Duplicate (0x430b60), Pack / Unpack (0x4312d0, 0x4314e0) and Explode
// (0x431280).
//
// The network folder can refresh the tree while a dialog is open, which deletes all tree items:
// after a dialog only paths are used, never the items from before.

#include "MainWindow.h"

#include "ClonkDialog.h"
#include "GroupEdit.h"
#include "Launcher.h"
#include "ListView.h"
#include "Menu.h"
#include "Network.h"
#include "OptionsDialog.h"
#include "PlayerProperties.h"
#include "Res.h"
#include "ScenDialogs.h"
#include "TextDoc.h"

#include <algorithm>
#include <random>

using namespace ui;
namespace fs = std::filesystem;

namespace {

constexpr Color MAGENTA = 0xFFFF00FF;

// NewDlg (IDD 3029): the type of the new item, T_Unknown for none
int newDialog(Window *owner, const std::string &location, bool developer, const ImageList *icons) {
  std::unique_ptr<ClonkDialog> dlg(createNewDialog(owner, location, developer, icons));
  if (dlg->exec() != IDOK)
    return T_Unknown;
  auto *list = dlg->item<ListView>(2203);
  const int i = list->firstSelected();
  return i < 0 ? T_Unknown : (int)list->itemData(i);
}

// ExplorerTree 0x42fcf0: may items of type src be dropped on target type (player view)?
bool dropAllowed(int src, int target, bool *as_portrait) {
  *as_portrait = false;
  switch (src) {
  case T_Directory:
  case T_Player: return target == T_Directory;
  case T_ScenarioFolder:
  case T_Scenario: return target == T_Directory || target == T_ScenarioFolder;
  case T_Bitmap: return *as_portrait = target == T_Player || target == T_CrewMember;
  case T_Definition:
  case T_ObjectFolder:
    return target == T_Directory || target == T_Definition || target == T_Scenario || target == T_ScenarioFolder;
  case T_CrewMember: return target == T_Player;
  default: return false;
  }
}

// external editor kind (type table) -> configuration key of the Extern page
const char *editorKey(int kind) {
  switch (kind) {
  case 1: return "Explorer\\EditorText";
  case 2: return "Explorer\\EditorBitmap";
  case 3: return "Explorer\\EditorSound";
  case 4: return "Explorer\\EditorRichText";
  case 5: return "Explorer\\EditorMusic";
  case 6: return "Explorer\\EditorScript";
  case 7: return "Explorer\\EditorZip";
  case 8: return "Explorer\\EditorDefinition";
  case 10: return "Explorer\\EditorHtml";
  default: return nullptr;
  }
}

bool isPacked(const ItemPath &path) { return !path.normalized().subs.empty(); }

// a name typed by the user as a file name in a group (Windows-1252) or on disk (UTF-8)
std::string fileName(const std::string &utf8, bool in_group) { return in_group ? toAnsi(utf8) : utf8; }

// names that would leave the group or directory
bool validFileName(const std::string &name) {
  return !name.empty() && name != "." && name != ".." && name.find_first_of("/\\:*?\"<>|") == std::string::npos;
}

fs::file_time_type modified(const std::string &file) {
  std::error_code ec;
  const auto t = fs::last_write_time(toPath(file), ec);
  return ec ? fs::file_time_type::min() : t;
}

// "Name2.ext": the first free number before the extension
std::string numbered(const std::string &name, int n) {
  const size_t dot = name.rfind('.');
  return dot == std::string::npos ? name + std::to_string(n) : name.substr(0, dot) + std::to_string(n) + name.substr(dot);
}

// C4Group_UnpackDirectory: a packed group file becomes a directory with its entries
bool unpackTo(const C4Group &grp, const std::string &dir, bool recursive) {
  std::error_code ec;
  fs::create_directories(toPath(dir), ec);
  if (ec)
    return false;
  for (const C4GroupEntry &e : grp.getEntries()) {
    if (!validFileName(e.name))
      return false;
    const std::string target = joinPath(dir, e.name);
    const std::vector<uint8_t> data = grp.getFile(e.name);
    C4Group child;
    if (e.is_group && child.loadFromMemory(data)) {
      if (recursive) {
        if (!unpackTo(child, target, true))
          return false;
      } else {
        // child groups stay packed files
        C4GroupWriter w;
        w.addFromGroup(child);
        w.setHeaderFrom(child);
        if (!w.writeToFile(target, true))
          return false;
      }
      continue;
    }
    if (!GroupEdit::writeFile(ItemPath(dir), e.name, data))
      return false;
  }
  return true;
}

} // namespace

ClonkDialog *createNewDialog(Window *owner, const std::string &location, bool developer, const ImageList *icons) {
  // NewDlg::OnInitDialog
  auto *dlg = new ClonkDialog(3029, owner);
  dlg->setTitle(res::str(50519));
  dlg->button(IDOK)->setText(res::str(50026));
  dlg->button(IDCANCEL)->setText(res::str(50006));
  dlg->item(2316)->setText(res::format(50221, {location})); // "in %s"
  auto *list = dlg->item<ListView>(2203);
  list->setImageList(nullptr, icons);
  for (int t = 0; t < T_Count; t++) {
    const ExplorerType &type = explorerType(t);
    if (type.newable >= (developer ? 1 : 2))
      list->addItem(res::str(type.name_id), type.icon, t);
  }
  // NM_DBLCLK = OK
  list->onDoubleClick = [dlg](int) { dlg->endModal(IDOK); };
  return dlg;
}

void MainWindow::initActions() {
  button(IDC_NEW)->onClick = [this] { newItem(); };
  button(IDC_RENAME)->onClick = [this] { renameItem(); };
  button(IDC_DELETE)->onClick = [this] { deleteItem(); };
  button(IDC_PROPERTIES)->onClick = [this] { showProperties(); };
  tree_->onKeyDown = [this](int key) { treeKey(key); };
  tree_->onContextMenu = [this](Point p) {
    // ExplorerTree::OnRButtonDown: the right button selects the item under the cursor, or nothing
    tree_->select(tree_->hitTest(p).item);
    contextMenu(tree_->mapToWindow(p));
  };
  // only Rename starts the editing
  tree_->onBeginLabelEdit = [this](TreeItem *) { return !renaming_; };
  tree_->onEndLabelEdit = [this](TreeItem *item, const std::string *text) {
    renaming_ = false;
    ExplorerItem *e = explorerItem(item);
    const std::string title = text ? trimmed(*text) : std::string();
    if (e && !title.empty() && title != e->title)
      App::post([this, alive = std::weak_ptr<int>(alive_), path = e->path, title] {
        if (!alive.expired())
          finishRename(path, title);
      });
    else if (refresh_pending_)
      App::post([this, alive = std::weak_ptr<int>(alive_)] {
        if (!alive.expired())
          refreshTree();
      });
    return false; // the tree is filled again
  };
  tree_->onDoubleClick = [this] {
    const bool open = openSelected();
    return open; // groups open and close
  };
  tree_->onBeginDrag = [this](TreeItem *item, Point pos, bool right) {
    ExplorerItem *e = explorerItem(item);
    if (!e || right) {
      tree_->endDrag();
      return;
    }
    dragged_ = e->path;
    const Rect r = tree_->itemRect(item, true);
    tree_->setDragImage(tree_->createDragImage(item), {pos.x - r.left + 19, pos.y - r.top});
  };
  tree_->onDragMove = [this](Point p) {
    TreeItem *target = tree_->rect().contains(p) ? tree_->hitTest(p).item : nullptr;
    tree_->setDropHilite(target);
  };
  tree_->onDragEnd = [this](Point p, bool cancelled) {
    tree_->setDropHilite(nullptr);
    const ItemPath source = dragged_;
    dragged_ = {};
    if (cancelled || !tree_->rect().contains(p) || source.isEmpty())
      return;
    ExplorerItem *target = explorerItem(tree_->hitTest(p).item);
    if (target && target->path == source)
      return;
    // ExplorerTree::OnLButtonUp: a copy, with Ctrl held a move
    const bool move = tree_->dragMods() & MOD_CONTROL;
    if (move && !canModify(findItem(source), true))
      return;
    dropItem(source, target ? target->path : ItemPath(), move, true, false);
  };
  onActivationChanged = [this](bool active) {
    // ExplorerDlg::OnActivateApp (0x414ef0)
    if (active)
      scanEditedItems();
  };
  edit_timer_ = App::startTimer(2000, [this] {
    if (launcher::cfg("Developer\\AutoEditScan", "1") == "1")
      scanEditedItems();
  });
}

bool MainWindow::filesDropped(Point p, const std::vector<std::string> &paths) {
  // ExplorerTree::OnDropFiles
  const Point tp = tree_->mapFromWindow(p);
  if (!tree_->rect().contains(tp))
    return false;
  ExplorerItem *target = explorerItem(tree_->hitTest(tp).item);
  const ItemPath group = target ? target->path : ItemPath();
  App::post([this, alive = std::weak_ptr<int>(alive_), group, paths] {
    for (const std::string &f : paths)
      if (alive.expired() || !dropItem(ItemPath(f), group, false, true, false))
        break;
  });
  return true;
}

bool MainWindow::dialogKey(const KeyEvent &e) {
  if (tree_->editing())
    return false; // Enter and Escape end the editing
  if (focusWidget() == tree_) {
    if (e.key == VK_RETURN) {
      openSelected(); // ExplorerDlg::OnOK (0x430910)
      return true;
    }
  }
  if (e.key == VK_ESCAPE)
    return true; // the main window does not close with Escape
  return Dialog::dialogKey(e);
}

// ExplorerDlg::OnOK (0x430910): edits editable items, starts scenarios
bool MainWindow::openSelected() {
  ExplorerItem *e = selectedItem();
  if (!e)
    return false;
  if (developer_view_ && explorerType(e->type).editor) {
    openInEditor();
    return true;
  }
  if (e->type == T_Scenario) {
    App::post([this, alive = std::weak_ptr<int>(alive_)] {
      if (!alive.expired())
        startGame();
    });
    return true;
  }
  return false;
}

void MainWindow::treeKey(int key) {
  switch (key) {
  case VK_SPACE: onActivate(); break;
  case VK_INSERT: newItem(); break;
  case VK_DELETE: deleteItem(); break;
  case VK_F2: renameItem(); break;
  case VK_F5: refreshTree(); break;
  case VK_F6:
    // switches between the views in developer mode (0x430960)
    if (launcher::developerMode())
      setDeveloperView(!developer_view_);
    break;
  case VK_APPS:
    if (TreeItem *it = tree_->selected()) {
      const Rect r = tree_->itemRect(it, true);
      contextMenu(tree_->mapToWindow({r.left, r.bottom}));
    } else {
      contextMenu(tree_->mapToWindow({0, 0}));
    }
    break;
  default: break;
  }
}

void MainWindow::contextMenu(Point pos) {
  ExplorerItem *e = selectedItem();
  std::vector<MenuItem> items;
  std::vector<std::function<void()>> actions;
  auto add = [&](int text_id, bool enabled, std::function<void()> fn) {
    MenuItem m;
    m.text = res::str(text_id);
    m.grayed = !enabled;
    actions.push_back(std::move(fn));
    m.id = (int)actions.size();
    items.push_back(m);
  };
  auto separator = [&] {
    MenuItem m;
    m.separator = true;
    items.push_back(m);
  };
  const bool locked = e && e->type == T_Definition && definitions_locked_;
  add(50023, true, [this] { newItem(); });
  add(e && e->activated ? 50009 : 50001, e && e->activatable && !locked, [this] { onActivate(); });
  add(50030, e, [this] { renameItem(); });
  add(50012, e, [this] { deleteItem(); });
  if (developer_view_)
    add(50014, e, [this] { duplicateItem(); });
  separator();
  add(50029, e && e->has_properties, [this] { showProperties(); });
  if (e && e->type == T_Scenario)
    add(50028, true, [this] { showPresets(); });
  if (developer_view_) {
    // Pack / Unpack and Explode for groups on disk
    const bool is_group = e && (explorerType(e->type).group || e->type == T_Directory) && !isPacked(e->path);
    const bool unpacked = e && GroupEdit::isDirectory(e->path);
    separator();
    add(unpacked ? 50027 : 50035, is_group && (unpacked || e->type != T_Directory), [this, unpacked] { packItem(unpacked, false); });
    add(50017, is_group && !unpacked && e->type != T_Directory, [this] { packItem(false, true); });
  }
  separator();
  const bool reference = isNetworkReference(e);
  if (reference)
    add(50022, true, [this] { sendNetworkMessage(); });
  add(reference ? 50021 : 50033, e && e->type == T_Scenario, [this] { startGame(); });
  PopupMenu::track(this, pos, std::move(items), res::menuFont(), [this, alive = std::weak_ptr<int>(alive_), actions](int id) {
    if (id <= 0 || id > (int)actions.size())
      return;
    // after the menu is gone: the actions run dialogs
    App::post([alive, fn = actions[id - 1]] {
      if (!alive.expired())
        fn();
    });
  });
}

// ExplorerTree 0x42fb50: "Title\Title\Title" of an item and its parents, "Working directory" for none
std::string MainWindow::itemLocation(const TreeItem *item) const {
  if (!item)
    return res::str(50706);
  std::string s;
  for (; item; item = item->parent()) {
    const ExplorerItem *e = explorerItem(item);
    s = (e ? e->title : item->text()) + (s.empty() ? "" : "\\" + s);
  }
  return s;
}

// ExplorerTree 0x430210: an original RedWolf item (its own group header, for files their group's)
bool MainWindow::isOriginalItem(const TreeItem *item) const {
  const ExplorerItem *e = explorerItem(item);
  if (!e)
    return false;
  if (e->original)
    return true;
  const bool group = explorerType(e->type).group || e->type == T_Directory;
  return !group && item->parent() && isOriginalItem(item->parent());
}

// ExplorerTree 0x430240: may the item be changed? Original items only where their parent is not
// original (check_parent: delete and move), network references never.
bool MainWindow::canModify(const TreeItem *item, bool check_parent) {
  const ExplorerItem *e = explorerItem(item);
  if (!e)
    return false;
  // the developer view with the child protection switched off allows everything
  if (developer_view_ && launcher::cfg("Explorer\\Kindersicherung", "1") == "0")
    return true;
  if (isNetworkReference(e)) {
    clonkMessage(this, res::str(51115)); // "Network reference items may not be edited."
    return false;
  }
  if (!isOriginalItem(item))
    return true;
  if (check_parent && (!item->parent() || !isOriginalItem(item->parent())))
    return true;
  clonkMessage(this, res::format(51108, {e->title}));
  return false;
}

void MainWindow::selectPath(const ItemPath &path) {
  if (TreeItem *it = findItem(path)) {
    tree_->select(it);
    tree_->ensureVisible(it);
  }
}

void MainWindow::newItem() {
  // ExplorerTree 0x42daf0. Player view: new items always go to the working directory
  if (!developer_view_)
    tree_->select(nullptr);
  TreeItem *target_item = tree_->selected();
  const ItemPath target = target_item ? explorerItem(target_item)->path : ItemPath();
  const int type = newDialog(this, itemLocation(target_item), developer_view_, icons_.get());
  if (type == T_Unknown)
    return;
  createItem(type, target);
}

void MainWindow::createItem(int type, const ItemPath &target) {
  if (target.isEmpty() && !launcher::registered() && type != T_Player) {
    clonkMessage(this, res::str(51120)); // organizing is for registered users
    return;
  }
  // the item is made in the working directory
  const std::string work = launcher::dataDir();
  std::string name;
  bool ok = true;
  if (type == T_Directory) {
    const std::string base = res::str(50704);
    name = base;
    for (int n = 2; fileExists(joinPath(work, name)); n++)
      name = base + " " + std::to_string(n);
    std::error_code ec;
    ok = fs::create_directory(toPath(joinPath(work, name)), ec);
  } else {
    const std::string base = std::string("New.") + explorerType(type).ext;
    name = base;
    for (int n = 2; fileExists(joinPath(work, name)); n++)
      name = numbered(base, n);
    const std::vector<uint8_t> tmpl = res::binary(explorerType(type).template_id);
    C4Group g;
    if (tmpl.empty()) {
      ok = false;
    } else if (tmpl.size() > 2 && tmpl[0] == 0x1e && tmpl[1] == 0x8c) {
      // group templates are packed groups: they stay packed, with the user as the maker
      ok = g.loadFromMemory(tmpl);
      if (ok) {
        C4GroupWriter w;
        w.addFromGroup(g);
        w.setMaker(GroupEdit::maker());
        ok = w.writeToFile(joinPath(work, name), true);
      }
    } else {
      ok = GroupEdit::writeFile(ItemPath(work), name, tmpl);
    }
  }
  if (!ok) {
    clonkMessage(this, res::str(50603)); // "Extract failure."
    return;
  }
  const ItemPath created = ItemPath(work).child(name);
  if (type == T_Player) {
    // a random portrait out of Graphics.c4g (0x42a470)
    C4Group gfx;
    std::vector<std::string> portraits;
    if (gfx.loadFromFile(joinPath(work, "Graphics.c4g")))
      for (const C4GroupEntry &e : gfx.getEntries())
        if (startsWithNoCase(e.name, "Portrait") && endsWithNoCase(e.name, ".bmp"))
          portraits.push_back(e.name);
    if (!portraits.empty()) {
      std::random_device rd;
      const std::vector<uint8_t> data = gfx.getFile(portraits[rd() % portraits.size()]);
      if (!data.empty())
        GroupEdit::writeFile(created, "Portrait.bmp", data);
    }
  }

  // moved to the target (0x42f1d0 without the question)
  ItemPath result = created;
  if (!target.isEmpty()) {
    if (!dropItem(created, target, true, false, type == T_Player)) {
      GroupEdit::remove(created);
      return;
    }
    result = target.child(name);
  } else {
    refreshTree();
  }
  if (TreeItem *it = findItem(result)) {
    tree_->select(it);
    tree_->setFocus();
    renameItem();
  }
}

// ExplorerTree 0x42c080: edits the label of the selected item
void MainWindow::renameItem() {
  TreeItem *it = tree_->selected();
  if (!it || !canModify(it, false))
    return;
  it = tree_->selected();
  if (!it)
    return;
  tree_->setFocus();
  tree_->ensureVisible(it);
  renaming_ = true;
  tree_->editLabel(it);
  renaming_ = tree_->editing();
}

// ExplorerTree::OnEndLabelEdit (0x42c3e0)
void MainWindow::finishRename(const ItemPath &old_path, const std::string &title) {
  const TreeItem *item = findItem(old_path);
  const ExplorerItem *e = explorerItem(item);
  if (!e)
    return;
  setStatus(res::format(51809, {e->title})); // "Renaming %s..."
  const int type = e->type;
  const std::string old_name = e->filename;

  // player view: the file is named after the title; developer view: the file name as typed
  std::string typed = title;
  if (!developer_view_ && *explorerType(type).ext)
    typed += std::string(".") + explorerType(type).ext;
  const std::string new_name = fileName(typed, isPacked(old_path));

  ItemPath path = old_path;
  bool ok = true;
  if (new_name != old_name) {
    const ItemPath renamed = path.parent().child(new_name);
    // only the case may change on file systems that ignore it
    const bool exists = !isPacked(path) && !equalsNoCase(new_name, old_name) && fileExists(renamed.toString());
    ok = validFileName(typed) && !exists && GroupEdit::rename(path, new_name);
    if (ok) {
      path = renamed;
      // the activation lists hold file names
      for (const char *key : {"Explorer\\Participants", "Explorer\\Definitions"}) {
        std::vector<std::string> list = launcher::splitList(launcher::cfg(key));
        for (std::string &m : list)
          if (equalsNoCase(m, old_name))
            m = new_name;
        launcher::setCfg(key, launcher::joinList(list));
      }
      launcher::saveConfig();
    }
  }
  // player view: the title inside the item follows the new name
  C4Group grp;
  if (ok && !developer_view_ && GroupEdit::open(path, grp)) {
    auto setTitle = [&](const char *file, const char *section, const char *key) {
      TextDoc doc(grp.getFile(file));
      doc.set(section, key, toAnsi(title));
      return GroupEdit::writeFile(path, file, doc.toBytes());
    };
    auto removeFile = [&](const char *file) { return !grp.hasEntry(file) || GroupEdit::remove(path.child(file)); };
    switch (type) {
    case T_Player: ok = setTitle("Player.txt", "Player", "Name"); break;
    case T_ScenarioFolder:
    case T_Group: ok = removeFile("Title.txt"); break;
    case T_Scenario: ok = setTitle("Scenario.txt", "Head", "Title") && removeFile("Title.txt"); break;
    case T_Definition:
      if (grp.hasEntry("DefCore.txt"))
        ok = setTitle("DefCore.txt", "DefCore", "Name");
      ok = ok && removeFile("Names.txt");
      break;
    default: break;
    }
  }
  if (!ok)
    clonkMessage(this, res::str(50612)); // "Rename failure."
  refreshTree();
  selectPath(path);
}

// ExplorerTree 0x42c0f0
void MainWindow::deleteItem() {
  TreeItem *it = tree_->selected();
  ExplorerItem *e = explorerItem(it);
  if (!e || !canModify(it, true))
    return;
  const ItemPath path = e->path;
  const std::string title = e->title;
  if (!clonkMessage(this, res::format(isOriginalItem(it) ? 51102 : 51127, {title}), MsgButtons::OKCancel))
    return;
  it = findItem(path);
  e = explorerItem(it);
  if (!e)
    return;
  setStatus(res::format(51801, {title})); // "Deleting %s..."
  if (e->activatable && e->activated && e->type != T_CrewMember)
    setActivated(it, false);
  if (!GroupEdit::remove(path)) {
    clonkMessage(this, res::str(50601)); // "Delete failure."
    refreshTree();
    return;
  }
  refreshTree();
  selectPath(path.parent());
}

// ExplorerTree 0x42f1d0: copies (or moves) an item into a group of the tree. An empty target is the
// working directory.
bool MainWindow::dropItem(const ItemPath &src, const ItemPath &target_path, bool move, bool confirm, bool is_new) {
  if (!is_new && !launcher::registered()) {
    clonkMessage(this, res::str(51120)); // organizing is for registered users
    return false;
  }
  const TreeItem *target_item = target_path.isEmpty() ? nullptr : findItem(target_path);
  const ExplorerItem *target = explorerItem(target_item);
  if (!target_path.isEmpty() && !target)
    return false;
  if (target && !explorerType(target->type).group && target->type != T_Directory) {
    clonkMessage(this, res::format(51137, {target->title})); // "Cannot copy any item to %s."
    return false;
  }
  if (target_item && !canModify(target_item, false))
    return false;

  ExplorerItem src_item;
  initExplorerItem(src_item, src, context());
  const int src_type = explorerTypeFor(src.name(), GroupEdit::isDirectory(src));
  bool as_portrait = false;
  if (!developer_view_ && target && !dropAllowed(src_type, target->type, &as_portrait)) {
    clonkMessage(this, res::format(51142, {res::str(explorerType(src_type).name_id), res::str(explorerType(target->type).name_id)}));
    return false;
  }
  // names on disk are UTF-8, names in groups Windows-1252
  const ItemPath dst_group = target ? target->path : ItemPath(launcher::dataDir());
  const bool to_group = isPacked(dst_group) || !GroupEdit::isDirectory(dst_group);
  std::string dst_name = as_portrait ? "Portrait.bmp" : src.name();
  if (!isPacked(src) && to_group)
    dst_name = toAnsi(dst_name);
  else if (isPacked(src) && !to_group)
    dst_name = fromWindows1252(dst_name);
  const std::string src_title = src_item.title.empty() ? src.name() : src_item.title;
  const std::string dst_title = itemLocation(target_item);

  // a group cannot go into itself
  const std::string src_string = src.normalized().toString(), dst_string = dst_group.normalized().toString();
  const ItemPath dst = dst_group.child(dst_name);
  const bool same = dst.normalized() == src.normalized();
  if (same && is_new)
    return true; // in place already
  if (same || dst_string == src_string || dst_string.compare(0, src_string.size() + 1, src_string + "/") == 0) {
    clonkMessage(this, res::str(50610)); // "An object cannot be copied onto itself."
    return false;
  }
  if (confirm) {
    const std::string question = as_portrait ? res::format(51128, {src_title, dst_title, res::str(51918)})
                                             : res::format(move ? 51129 : 51126, {src_title, dst_title});
    if (!clonkMessage(this, question, MsgButtons::OKCancel))
      return false;
  }
  setStatus(res::format(move ? 51806 : 51800, {src_title, dst_title})); // "Copying / Moving %s to %s..."
  if (!GroupEdit::copy(src, dst_group, dst_name)) {
    clonkMessage(this, res::str(move ? 50607 : 50600));
    return false;
  }
  const bool removed = !move || GroupEdit::remove(src);
  if (!removed)
    clonkMessage(this, res::str(50607));
  refreshTree();
  selectPath(dst);
  return removed;
}

// ExplorerTree 0x431000: "Message" to the host of a reference
void MainWindow::sendNetworkMessage() {
  const ExplorerItem *e = selectedItem();
  NetReference ref;
  if (!net_ || !e || !Network::readReference(e->path, ref) || ref.host_name.empty() || ref.host_address.empty())
    return;
  std::string text;
  if (clonkPrompt(this, res::format(51106, {ref.host_name}), text))
    net_->sendMessage(ref, text);
}

void MainWindow::showProperties() {
  ExplorerItem *e = selectedItem();
  if (!e || !e->has_properties)
    return;
  const ItemPath path = e->path;
  if (e->type == T_Player) {
    if (editPlayerProperties(this, path, e->title))
      refreshTree();
  } else if (e->type == T_Scenario) {
    // original scenarios are saved as a copy in the working directory, which is then selected
    ItemPath saved_to = path;
    if (editScenarioProperties(this, path, e->title, &saved_to)) {
      refreshTree();
      selectPath(saved_to);
    }
  }
}

void MainWindow::showPresets() {
  ExplorerItem *e = selectedItem();
  if (e && e->type == T_Scenario && editScenarioDefinitions(this, e->path, e->title))
    refreshTree();
}

// ---------------------------------------------------------------------------- developer mode tools

// ExplorerTree 0x42d7b0: opens the selected item in its external editor
void MainWindow::openInEditor() {
  TreeItem *it = tree_->selected();
  ExplorerItem *e = explorerItem(it);
  const char *key = e ? editorKey(explorerType(e->type).editor) : nullptr;
  if (!key)
    return;
  setStatus(res::str(51802)); // "Preparing edit..."
  // already being edited: only the editor comes up again (0x411700, 0x411740)
  std::string file;
  for (const EditedItem &ed : edited_)
    if (ed.path == e->path && fileExists(ed.file))
      file = ed.file;
  if (file.empty()) {
    const ItemPath path = e->path.normalized();
    if (path.subs.empty()) {
      file = path.disk; // a file on disk is edited in place
    } else {
      // extracted from the group into a temporary directory of its own: items of the same name
      // from different groups may be open together
      std::error_code ec;
      std::vector<uint8_t> data;
      fs::path dir;
      std::random_device rd;
      const fs::path base = fs::temp_directory_path(ec) / "ClonkPlanetEdit";
      fs::create_directories(base, ec);
      do
        dir = base / std::to_string(rd());
      while (!fs::create_directory(dir, ec) && !ec);
      const std::string name = fromWindows1252(path.name());
      file = joinPath(fromPath(dir), name);
      if (ec || !validFileName(name) || !GroupEdit::readItem(path, data) || !GroupEdit::writeFile(ItemPath(fromPath(dir)), name, data)) {
        clonkMessage(this, res::str(50602)); // "Edit failure."
        return;
      }
      edited_.push_back({path, file, modified(file), isOriginalItem(it)});
    }
  }
  const std::string editor = launcher::cfg(key);
  if (launcher::cfg("Explorer\\EditorUseShell", "1") == "1" || editor.empty())
    App::openUrl(file);
  else if (!App::startProcess(editor, {file}, launcher::baseDir(), nullptr))
    clonkMessage(this, res::str(50602));
  setStatus("");
}

// 0x410df0: writes modified files back into their groups
void MainWindow::scanEditedItems() {
  if (scanning_ || edited_.empty() || isBlocked() || tree_->editing() || gameRunning())
    return;
  scanning_ = true;
  bool changed = false;
  for (size_t i = 0; i < edited_.size(); i++) {
    const auto time = modified(edited_[i].file);
    if (time == fs::file_time_type::min() || time == edited_[i].time)
      continue;
    edited_[i].time = time;
    const EditedItem ed = edited_[i];
    std::vector<uint8_t> data;
    if (!GroupEdit::readItem(ItemPath(ed.file), data))
      continue;
    const std::string title = fromWindows1252(ed.path.name());
    if (ed.original) {
      // "... may not be saved at it's former location. Save modification to working directory?"
      if (!clonkMessage(this, res::format(51130, {title}), MsgButtons::OKCancel))
        continue;
      if (!GroupEdit::copy(ItemPath(ed.file), ItemPath(launcher::dataDir()), title))
        clonkMessage(this, res::str(50606));
    } else {
      setStatus(res::format(51803, {title})); // "Loading %s..."
      if (!GroupEdit::writeFile(ed.path.parent(), ed.path.name(), data))
        clonkMessage(this, res::str(50606)); // "File modification failure."
    }
    changed = true;
  }
  scanning_ = false;
  if (changed)
    refreshTree();
}

// 0x430b60: a copy with the first free number before the extension, in the same group
void MainWindow::duplicateItem() {
  const ExplorerItem *e = selectedItem();
  if (!e)
    return;
  const ItemPath path = e->path, parent = path.parent();
  const std::string title = e->title;
  C4Group grp;
  const bool dir = GroupEdit::isDirectory(parent);
  if (!dir && !GroupEdit::open(parent, grp))
    return;
  std::string name;
  for (int n = 2;; n++) {
    name = numbered(path.name(), n);
    if (!(dir ? fileExists(parent.child(name).normalized().toString()) : grp.hasEntry(name)))
      break;
  }
  setStatus(res::format(51800, {title, itemLocation(tree_->selected()->parent())})); // "Copying %s to %s..."
  if (!GroupEdit::copy(path, parent, name)) {
    clonkMessage(this, res::str(50606));
    return;
  }
  refreshTree();
  selectPath(parent.child(name));
}

void MainWindow::packItem(bool pack, bool recursive) {
  TreeItem *it = tree_->selected();
  const ExplorerItem *e = explorerItem(it);
  if (!e || !canModify(it, false))
    return;
  const ItemPath path = e->path.normalized();
  if (!path.subs.empty() || GroupEdit::isDirectory(path) != pack)
    return; // only groups on disk
  setStatus(res::format(pack ? 51807 : 51811, {e->title})); // "Packing / Unpacking %s..."
  // the new item is complete before the old one goes: that one is renamed and removed last
  const std::string tmp = path.disk + ".tmp", old = path.disk + ".old";
  std::error_code ec;
  C4Group grp;
  bool ok = !fileExists(tmp) && !fileExists(old);
  if (ok) {
    if (pack) {
      C4GroupWriter w;
      ok = grp.loadFromDirectory(path.disk);
      if (ok) {
        w.addFromGroup(grp);
        w.setMaker(GroupEdit::maker());
        ok = w.writeToFile(tmp, true);
      }
    } else {
      ok = grp.loadFromFile(path.disk) && unpackTo(grp, tmp, recursive);
    }
    if (ok) {
      fs::rename(toPath(path.disk), toPath(old), ec);
      ok = !ec;
      if (ok) {
        fs::rename(toPath(tmp), toPath(path.disk), ec);
        if (ec) {
          ok = false;
          std::error_code back;
          fs::rename(toPath(old), toPath(path.disk), back);
        } else {
          fs::remove_all(toPath(old), ec);
        }
      }
    }
    if (!ok)
      fs::remove_all(toPath(tmp), ec);
  }
  if (!ok)
    clonkMessage(this, res::str(pack ? 50609 : 50605));
  refreshTree();
  selectPath(path);
}
