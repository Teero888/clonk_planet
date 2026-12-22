/* The main window (ExplorerDlg, template 3002): the tree of players and scenarios, the preview,
   the description and the buttons. */

#pragma once

#include "Dialog.h"
#include "Explorer.h"
#include "ImageList.h"
#include "RichEdit.h"
#include "TreeView.h"

#include <memory>

class Network;

// NewDlg (IDD 3029), the list of the types that can be made
class ClonkDialog;
ClonkDialog *createNewDialog(ui::Window *owner, const std::string &location, bool developer, const ui::ImageList *icons);

class MainWindow : public ui::Dialog {
public:
  enum { IDD = 3002 };
  enum {
    IDC_TREE = 2381,
    IDC_DESC = 2221,
    IDC_NEW = 2055,
    IDC_ACTIVATE = 2025,
    IDC_RENAME = 2058,
    IDC_DELETE = 2039,
    IDC_PROPERTIES = 2057,
    IDC_MODE = 2368,
    IDC_PLAYER = 2219,
    IDC_DEVELOPER = 2220,
    IDC_START = 2070,
    IDC_QUIT = 2049,
    IDC_SEPARATOR = 2290,
    IDC_PREVIEW = 2016,
    IDC_AUTHOR = 2267,
    IDC_ANIMATION = 2000,
    IDC_STATUS = 2357,
    IDC_DESC_BELOW = 2191, // hidden frames: the description below the picture
    IDC_DESC_FULL = 2189,  // and without one
  };
  // bitmaps of the tree's image lists
  enum { BMP_TREE_ICONS = 1015, BMP_TREE_STATES = 1016 };

  MainWindow();
  ~MainWindow() override;
  void paint(ui::Canvas &c) override;
  bool dialogKey(const ui::KeyEvent &e) override;
  bool filesDropped(ui::Point p, const std::vector<std::string> &paths) override;
  void resized() override;
  // The developer view's saved window position, for opening there
  bool savedPosition(ui::Point *p) const {
    if (has_saved_pos_)
      *p = saved_pos_;
    return has_saved_pos_;
  }

  ui::TreeView *tree() const { return tree_; }
  // Fills the tree again, keeping the selection and the expanded groups
  void refreshTree();
  // Player (false) or developer view (true)
  void setDeveloperView(bool developer);
  bool developerView() const { return developer_view_; }

  // Menu commands (menu resource 128)
  enum { IDM_ABOUT = 4000, IDM_CONTENTS = 4001, IDM_CREDITS = 4002, IDM_WEBSITE = 4003, IDM_OPTIONS = 4005, IDM_REGISTRATION = 4006 };
  // ExplorerDlg::LocalizeMenu (0x413e10): the menu with the texts of the current language
  void createMenu();
  void applyTexts();
  // the options (menu Options, the planet symbol's Properties on the network page)
  void showOptions(bool network_page);
  void menuCommand(int id);

  // ExplorerDlg::SetStatus (0x414a50): the status line; the 3 second timer 0x8707 clears a
  // message that survived a whole tick, so it shows for 3 to 6 seconds
  void setStatus(const std::string &text);
  void statusTick();

  // ExplorerDlg::NetworkInit (0x414fe0) at OnInitDialog: starts the network watch (not in test
  // renders). Network.c4f is removed again when the window goes.
  void startNetwork();
  Network *network() const { return net_.get(); }

  // ExplorerDlg::OnStartClicked (0x413720): checks, network dialog, then the engine runs while
  // the window is hidden
  void startGame();
  bool gameRunning() const { return game_running_; }
  // The quick start screen, if it is on (after the window is shown)
  void showQuickStart();
  // QuickStartDlg FUN_004264a0: a scenario with the first player files, without the checks
  void startQuickGame(const ItemPath &scenario, int max_players);
  // A scenario in the Network folder with [Head] NetworkReference
  bool isNetworkReference(const ExplorerItem *item) const;

  ExplorerItem *explorerItem(const ui::TreeItem *item) const;
  ExplorerItem *selectedItem() const;
  // Tree item of a path; loads the groups on the way
  ui::TreeItem *findItem(const ItemPath &path);

  // The actions (MainWindowActions.cpp); public for the tests
  // ExplorerTree 0x42daf0: New asks for the type; the item is created in the target group (empty:
  // the working directory) and its name edited
  void newItem();
  void createItem(int type, const ItemPath &target);
  void renameItem();
  void finishRename(const ItemPath &path, const std::string &title);
  void deleteItem();
  // ExplorerTree 0x42f1d0: copies or moves an item into a group of the tree
  bool dropItem(const ItemPath &src, const ItemPath &target, bool move, bool confirm, bool is_new);
  void duplicateItem();
  void packItem(bool pack, bool recursive);
  void openInEditor();
  void scanEditedItems();
  void showProperties();
  void showPresets();
  void contextMenu(ui::Point pos);
  void selectPath(const ItemPath &path);
  // the title and the maker of written groups follow the registration
  void applyRegistration();
  // "Title\Title" of an item, "Working directory" for none
  std::string itemLocation(const ui::TreeItem *item) const;
  const ui::ImageList *icons() const { return icons_.get(); }

private:
  void initActions();
  void treeKey(int key);
  bool openSelected();
  void sendNetworkMessage();
  bool isOriginalItem(const ui::TreeItem *item) const;
  bool canModify(const ui::TreeItem *item, bool check_parent);
  std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  bool renaming_ = false, refresh_pending_ = false, scanning_ = false;
  ItemPath dragged_;
  struct EditedItem {
    ItemPath path;
    std::string file;
    std::filesystem::file_time_type time;
    bool original;
  };
  std::vector<EditedItem> edited_; // extracted for external editors
  int edit_timer_ = 0;

  // window modes of the views (0x414ce0) and the anchored layout (WM_SIZE)
  void applyWindowMode();
  void saveWindowPlacement();
  ui::Size initial_size_, layout_size_;
  ui::Point saved_pos_;
  bool has_saved_pos_ = false;

  bool status_old_ = false;
  int status_timer_ = 0;

  // The network watch and the planet symbol (0x414fe0, 0x415a00, 0x415a40, 0x415ac0)
  std::unique_ptr<Network> net_;
  void networkSymbolClicked(ui::MouseButton button, ui::Point pos);
  void toggleNetwork();

  // The round (MainWindowGame.cpp)
  bool game_running_ = false;
  ui::Window *quick_start_ = nullptr; // the quick start screen while it is shown
  void runEngine(const std::vector<std::string> &args);
  // the owner of the messages: the topmost of the two
  ui::Window *messageOwner() { return quick_start_ ? quick_start_ : this; }
  bool validateStart(const ExplorerItem *scenario);
  void gameFinished(int exit_code);
  void showAfterGame();
  // after a round: Clonk4.log if the engine reported errors (LogDlg, IDD 3007)
  void showRoundLog();
  // after a round: promotions (EvaluationDlg, IDD 3024)
  void evaluatePlayers();
  std::string playerRankName(int rank);

  ExplorerContext context() const;
  // ExplorerTree::Init (0x42b960): styles, font and image lists of the view
  void applyViewMode();
  // ExplorerTree::InsertItem (0x42bd30)
  ui::TreeItem *insertItem(ui::TreeItem *parent, std::unique_ptr<ExplorerItem> item);
  // TVN_ITEMEXPANDING: the "Empty" placeholder is replaced by the group's items
  void loadChildren(ui::TreeItem *item);
  // State image of an activatable item (0x433250)
  int stateImage(const ExplorerItem &item) const;
  void updateStateImage(ui::TreeItem *item);
  // ExplorerDlg::ShowItemInfo (0x4131d0)
  void showItemInfo(ExplorerItem *item);
  // Scenario [Definitions]: required packs locked on, the others off
  void updatePackageLocks(ExplorerItem *selected);
  void setActivated(ui::TreeItem *item, bool activated);
  // ExplorerTree 0x42d880: by the user, who cannot deactivate Objects.c4d
  void toggleActivated(ui::TreeItem *item);
  void onActivate();

  // The item's picture in the preview frame (WM_PAINT 0x413000)
  void paintPicture(ui::Canvas &c);

  ui::TreeView *tree_ = nullptr;
  ui::RichEdit *desc_ = nullptr;
  ui::Image picture_;
  bool picture_transparent_ = false;
  std::unique_ptr<ui::ImageList> icons_, states_;
  int icon_count_ = 0; // images of the bitmap; custom icons come after them
  bool developer_view_ = false;
  bool definitions_locked_ = false;
  std::vector<std::string> required_definitions_;
};
