/* QuickStartDlg (IDD 3025): the quick start screen, shown after the start in the player view
   unless Explorer\ShowQuickStart is off.

   The main page has three pictures that open the scenario folders Tutorial.c4f\Mouse.c4f,
   Tutorial.c4f\Keyboard.c4f and Easy.c4f. The page of a folder shows its scenarios, three at a
   time ("<" and ">" scroll by one, "^" goes back); the one under the mouse shows its description,
   a click starts it. */

#pragma once

#include "ClonkDialog.h"
#include "Explorer.h"
#include "RichEdit.h"

#include <functional>
#include <vector>

class QuickStartDialog : public ClonkDialog {
public:
  explicit QuickStartDialog(ui::Window *owner);
  ~QuickStartDialog() override;

  // ExplorerDlg::OnInitDialog (0x412e10): Explorer\ShowQuickStart, in the player view
  static bool enabled();

  // FUN_004264a0: starts a scenario
  std::function<void(const ItemPath &scenario, int max_players)> onStart;

  // FUN_00425930: opens a scenario folder ("Tutorial.c4f/Mouse.c4f")
  bool openFolder(const std::string &folder);
  void scroll(int delta);
  void back();
  int itemCount() const { return (int)items_.size(); }

  void paint(ui::Canvas &c) override;
  void mouseMove(const ui::MouseEvent &e) override;
  void mouseUp(const ui::MouseEvent &e) override;
  bool dialogKey(const ui::KeyEvent &e) override;

private:
  struct Entry {
    ExplorerItem item;
    ExplorerInfo info;
    int max_players = 0;
  };
  const Entry *entryAt(int index) const;
  int hitTest(ui::Point p) const;
  void setFrames(int hover);
  void repaintSlots();
  ui::Image slotBase(int slot) const;
  void updateButtons();
  void updateDescription();

  std::vector<Entry> items_; // of the folder page
  int first_ = 0;            // the item in the first slot
  int hover_ = 0;            // the picture under the mouse, 1-3
  // the statics 2310-2312: the width of their frame, and what the screen shows there
  int frames_[3] = {0, 0, 0};
  bool statics_visible_ = false;
  ui::Image slot_images_[3];
  ui::RichEdit *desc_ = nullptr;
};
