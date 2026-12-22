/* The options (ExplorerDlg 0x4142c0: CPropertySheet "Options" with the pages Program, Graphics,
   Sound, Keyboard, Game Pad, Network, and Extern and Developer in developer mode). In this port
   it has the Clonk look of Scenario Properties: marble, Comic Sans, owner drawn tabs and textured
   buttons, by decision. */

#pragma once

#include "ClonkDialog.h"

#include <memory>
#include <vector>

namespace ui {
class ImageList;
class TabControl;
}

// A page: the original's dialog template as a child, its values read from the configuration in
// the constructor and written back by apply() (the sheet's IDOK, FUN_00420030)
class OptPage : public ui::DialogPage {
public:
  OptPage(int idd, ui::Widget *parent);
  int idd() const { return idd_; }
  // CPropertyPage::OnOK of every page when the sheet closes with OK
  virtual void onOK() {}
  virtual void apply() = 0;
  // the dialog the page is in (for message boxes)
  ui::Window *dialog() const { return window(); }

  // false: the pages in the plain look of the original (renders for comparisons)
  static bool skinned_pages;

  static int cfgInt(const std::string &key, int def);
  static void setCfgInt(const std::string &key, int value);
  void paint(ui::Canvas &c) override;
  bool checked(int id) const;
  void setChecked(int id, bool on);

private:
  int idd_;
};

class OptionsDialog : public ClonkDialog {
public:
  // network_page: opened on the network page (the planet symbol's "Properties")
  OptionsDialog(ui::Window *owner, bool network_page = false);
  ~OptionsDialog() override;

  int pageCount() const { return (int)pages_.size(); }
  OptPage *page(int index) const { return index >= 0 && index < pageCount() ? pages_[index] : nullptr; }
  void setActivePage(int index);
  int activePage() const;
  ui::TabControl *tabs() const { return tabs_; }

  // Ctrl+Tab, Ctrl+Page Down: the next page; with Shift or Page Up the previous one
  bool keyDown(const ui::KeyEvent &e) override;

private:
  ui::TabControl *tabs_ = nullptr;
  std::unique_ptr<ui::ImageList> icons_;
  std::vector<OptPage *> pages_;
  void onOK();
};

// PromptDlg (IDD 3004): a line of text; false if cancelled
bool clonkPrompt(ui::Window *owner, const std::string &prompt, std::string &value, bool password = false);
