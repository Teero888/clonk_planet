/* The Clonk Planet launcher, on its own toolkit (launcher/ui).

   clonk_launcher [--render out.png] [--data dir] [--set key=value]... [--expand path]...
                     [--select path]

   --render  draws the main window offscreen into a PNG (for comparisons with the original)
   --data    the directory shown in the tree instead of the game's planet_data
   --set     a configuration value for this run (e.g. Explorer\\Participants=Joki.c4p)
   --expand, --select  tree items by their path below the data directory (Worlds.c4f/Arctic.c4s)
   --status shows a status message, --idle lets the status timer clear it (two ticks)
   --message renders the message dialog with this text instead of the main window
   --options PAGE renders the options on that page (0 Program .. 5 Network), --plain-pages in
     the plain look of the original's pages
   --dialog IDD renders that dialog (3009 the network start dialog) instead of the main window,
     --focus ID with the focus on one of its controls
   --menu N opens menu N of the menu bar (0 Options, 1 Help); --mouse x,y moves the mouse there
     (client pixels, negative y on the menu bar); --nofocus takes the focus from the tree */

#include "ClonkDialog.h"
#include "DefinitionDB.h"
#include "IDSelectDlg.h"
#include "NetInfo.h"
#include "NetStartDialog.h"
#include "OptionsDialog.h"
#include "PlayerProperties.h"
#include "Help.h"
#include "Launcher.h"
#include "ListView.h"
#include "MainWindow.h"
#include "Menu.h"
#include "MenuEntry.h"
#include "Music.h"
#include "QuickStart.h"
#include "About.h"
#include "RichEdit.h"
#include "Res.h"
#include "TabControl.h"
#include "ScenDialogs.h"
#include "Sound.h"
#include "Splash.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace {

std::filesystem::path exeDir() {
#ifdef _WIN32
  wchar_t buf[MAX_PATH];
  const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
  return std::filesystem::path(std::wstring(buf, n)).parent_path();
#elif defined(__APPLE__)
  char buf[4096];
  uint32_t size = sizeof buf;
  if (_NSGetExecutablePath(buf, &size) == 0)
    return std::filesystem::canonical(buf).parent_path();
  return std::filesystem::current_path();
#else
  std::error_code ec;
  const std::filesystem::path p = std::filesystem::read_symlink("/proc/self/exe", ec);
  return ec ? std::filesystem::current_path() : p.parent_path();
#endif
}

} // namespace

int main(int argc, char **argv) {
  const char *render_path = nullptr, *data_path = nullptr, *select_path = nullptr, *message_text = nullptr,
             *status_text = nullptr, *window_name = nullptr;
  bool idle = false, help_key = false;
  int open_menu = -1, dialog_id = 0, focus_id = 0, page = -1, caption = 0, list_item = -1, options_page = -1;
  unsigned category = 0;
  bool no_focus = false;
  const char *mouse_pos = nullptr;
  std::vector<std::string> settings, expand_paths;
  for (int i = 1; i < argc; i++) {
    // options without a value
    if (!strcmp(argv[i], "--plain-pages")) {
      OptPage::skinned_pages = false;
      continue;
    }
    if (!strcmp(argv[i], "--f1")) {
      help_key = true;
      continue;
    }
    if (!strcmp(argv[i], "--nofocus") || !strcmp(argv[i], "--idle")) {
      (argv[i][2] == 'n' ? no_focus : idle) = true;
      continue;
    }
    if (i + 1 >= argc)
      break;
    if (!strcmp(argv[i], "--render"))
      render_path = argv[++i];
    else if (!strcmp(argv[i], "--data"))
      data_path = argv[++i];
    else if (!strcmp(argv[i], "--set"))
      settings.push_back(argv[++i]);
    else if (!strcmp(argv[i], "--expand"))
      expand_paths.push_back(argv[++i]);
    else if (!strcmp(argv[i], "--select"))
      select_path = argv[++i];
    else if (!strcmp(argv[i], "--status"))
      status_text = argv[++i];
    else if (!strcmp(argv[i], "--message"))
      message_text = argv[++i];
    else if (!strcmp(argv[i], "--window"))
      window_name = argv[++i];
    else if (!strcmp(argv[i], "--dialog"))
      dialog_id = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--options"))
      options_page = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--page"))
      page = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--item"))
      list_item = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--category"))
      sscanf(argv[++i], "%u,%d", &category, &caption);
    else if (!strcmp(argv[i], "--focus"))
      focus_id = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--menu"))
      open_menu = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--mouse"))
      mouse_pos = argv[++i];
  }

  if (!ui::App::init(render_path != nullptr)) {
    fprintf(stderr, "Cannot initialize the display\n");
    return 1;
  }
  const std::filesystem::path dir = exeDir();
  const std::filesystem::path planet_dir = dir / PLANET_DATA_DIR, launcher_dir = dir / LAUNCHER_DATA_DIR;
  if (!res::load(launcher_dir.string(), planet_dir.string())) {
    fprintf(stderr, "Cannot load the launcher data from %s\n", launcher_dir.string().c_str());
    return 1;
  }
  launcher::init(dir.string());
  // test renders never write the user's configuration
  if (render_path)
    launcher::setConfigReadOnly(true);
  ui::RichEdit::setFontResolver([](const std::string &face, int height, int weight, bool, bool underline, bool strike) {
    return res::faceFont(face, height, weight, underline, strike);
  });
  if (data_path)
    launcher::setDataDir(data_path);
  for (const std::string &kv : settings) {
    const size_t eq = kv.find('=');
    if (eq != std::string::npos)
      launcher::setCfg(kv.substr(0, eq), kv.substr(eq + 1));
  }
  res::setLanguage(launcher::language());
  res::setFrontendFontSize(launcher::cfgInt("General\\FEFontSize", 9));

  ui::Window::setDefaultIcon(ui::Image::load(res::path("icon", 6007)));
  if (!render_path)
    showSplash((planet_dir / "Splash.c4v").string());

  MainWindow w;
  w.button(MainWindow::IDC_QUIT)->onClick = [&w] { w.close(); };
  // a path below the data directory as a tree item
  auto treeItem = [&w](const std::string &rel) -> ui::TreeItem * {
    ItemPath p(launcher::dataDir());
    size_t start = 0;
    while (start < rel.size()) {
      size_t end = rel.find('/', start);
      if (end == std::string::npos)
        end = rel.size();
      p = p.child(rel.substr(start, end - start));
      start = end + 1;
    }
    ui::TreeItem *it = w.findItem(p);
    if (!it)
      fprintf(stderr, "No tree item %s\n", rel.c_str());
    return it;
  };
  for (const std::string &rel : expand_paths)
    if (ui::TreeItem *it = treeItem(rel))
      w.tree()->expand(it, ui::TVE_EXPAND);
  if (select_path)
    if (ui::TreeItem *it = treeItem(select_path))
      w.tree()->select(it);
  if (status_text)
    w.setStatus(status_text);
  if (idle) {
    w.statusTick();
    w.statusTick();
  }
  ui::Point pos;
  if (w.savedPosition(&pos))
    w.open(pos);
  else
    w.open();
  if (render_path && options_page >= 0) {
    // the options on a page
    auto dlg = std::make_unique<OptionsDialog>(&w);
    dlg->setActivePage(options_page);
    dlg->open();
    if (no_focus)
      dlg->setFocusWidget(nullptr);
    else if (focus_id)
      if (OptPage *p = dlg->page(options_page); p && p->item(focus_id))
        dlg->setFocusWidget(p->item(focus_id));
    if (OptPage *p = dlg->page(options_page)) {
      const ui::Rect g = p->geometry();
      printf("page %d,%d,%d,%d\n", g.left, g.top, g.right, g.bottom);
    }
    const bool ok = dlg->render().savePng(render_path);
    dlg.reset();
    ui::App::shutdown();
    return ok ? 0 : 1;
  }
  if (render_path && dialog_id) {
    // a dialog over the main window
    std::unique_ptr<ClonkDialog> dlg;
    if (dialog_id == 3009)
      dlg = std::make_unique<NetStartDialog>(&w);
    else if (dialog_id == 3029)
      dlg.reset(createNewDialog(&w, w.itemLocation(nullptr), false, w.icons()));
    else if (dialog_id == 3023) {
      auto p = std::make_unique<PlayerPropertiesDialog>(&w, w.selectedItem() ? w.selectedItem()->title : "");
      p->setValues(0, 1, 1);
      dlg = std::move(p);
    }
    else if (dialog_id == 3027 && w.selectedItem()) {
      auto p = std::make_unique<ScenarioPropertiesDialog>(&w);
      if (!p->load(w.selectedItem()->path, w.selectedItem()->title))
        return 1;
      p->showPage(std::max(0, page));
      dlg = std::move(p);
    } else if (dialog_id == 3028 && w.selectedItem()) {
      auto p = std::make_unique<ScenarioDefinitionsDialog>(&w);
      p->load(w.selectedItem()->path, w.selectedItem()->title);
      dlg = std::move(p);
    } else if (dialog_id == 3003 && w.selectedItem()) {
      // the object selection with the vehicles; the page is the view mode
      static DefinitionDB defs;
      defs.loadForScenario(w.selectedItem()->path, Scen::Core());
      launcher::setCfg("UnitSelectDlg\\m_ViewMode", std::to_string(std::max(0, page)));
      auto p = std::make_unique<IDSelectDlg>(&w, category ? category : C4D::SelectVehicle, res::str(caption ? caption : 51715), &defs);
      dlg = std::move(p);
    } else if (dialog_id == 3025) {
      // --page 1-3: the folder pages
      auto q = std::make_unique<QuickStartDialog>(&w);
      static const char *const FOLDERS[] = {"Tutorial.c4f/Mouse.c4f", "Tutorial.c4f/Keyboard.c4f", "Easy.c4f"};
      if (page >= 1 && page <= 3)
        q->openFolder(FOLDERS[page - 1]);
      dlg = std::move(q);
    } else
      dlg = std::make_unique<ClonkDialog>(dialog_id, &w);
    if (list_item >= 0)
      for (ui::Widget *c : dlg->children())
        if (auto *l = dynamic_cast<ui::ListView *>(c)) {
          l->clearSelection();
          l->setSelected(list_item, true);
          l->setFocusedItem(list_item);
        }
    dlg->open();
    if (no_focus)
      dlg->setFocusWidget(nullptr);
    else if (focus_id && dlg->item(focus_id))
      dlg->setFocusWidget(dlg->item(focus_id));
    // --mouse in a dialog, several positions with ;
    for (const char *p = mouse_pos; p; p = strchr(p, ';') ? strchr(p, ';') + 1 : nullptr) {
      int x = 0, y = 0;
      if (sscanf(p, "%d,%d", &x, &y) == 2)
        dlg->injectMouseMove({x, y});
      // "x,y!": a click
      const char *end = strpbrk(p, ";!");
      if (end && *end == '!') {
        dlg->injectMouseButton({x, y}, ui::MouseButton::Left, true, 0);
        dlg->injectMouseButton({x, y}, ui::MouseButton::Left, false, 0);
      }
    }
    const bool ok = dlg->render().savePng(render_path);
    dlg.reset();
    ui::App::shutdown();
    return ok ? 0 : 1;
  }
  if (render_path && window_name) {
    // --window about, credits, netinfo, help or a help topic (t134.html)
    const std::string name = window_name;
    std::unique_ptr<ui::Window> win;
    if (name == "about" || name == "credits")
      win = std::make_unique<PictureDialog>(&w, name == "about" ? 1000 : 1010, name == "about" ? aboutText() : "");
    else if (name == "netinfo")
      win = std::make_unique<NetInfoDialog>(&w, readNetInfo());
    else
      win = help::testWindow(&w, name == "help" ? "" : name);
    win->open();
    const bool ok = win->render().savePng(render_path);
    win.reset();
    ui::App::shutdown();
    return ok ? 0 : 1;
  }
  if (render_path && message_text) {
    // the message dialog over the main window
    std::unique_ptr<ClonkDialog> dlg(createMessageDialog(&w, message_text, MsgButtons::OKCancel));
    dlg->open();
    const bool ok = dlg->render().savePng(render_path);
    dlg.reset();
    ui::App::shutdown();
    return ok ? 0 : 1;
  }
  if (no_focus)
    w.setFocusWidget(nullptr);
  if (open_menu >= 0 && w.menuBar())
    w.menuBar()->openMenu(open_menu, false);
  if (mouse_pos) {
    int x = 0, y = 0;
    if (sscanf(mouse_pos, "%d,%d", &x, &y) == 2)
      w.injectMouseMove({x, y});
  }
  if (help_key)
    w.injectKey({0x70}, true); // VK_F1 (a macro of windows.h)
  if (render_path) {
    const bool ok = w.render().savePng(render_path);
    ui::App::shutdown();
    return ok ? 0 : 1;
  }
#if !defined(_WIN32) && !defined(__APPLE__)
  updateMenuEntry((dir / "clonk_launcher").string(), res::path("icon", 6007));
#endif
  // ExplorerDlg::OnInitDialog: the music, then the quick start screen
  music::update();
  w.startNetwork();
  ui::App::post([&w] { w.showQuickStart(); });
  ui::App::run();
  music::stop();
  sound::shutdown();
  ui::App::shutdown();
  return 0;
}
