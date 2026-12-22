/* Menus as Windows XP draws them with flat menus (the Luna default): a menu bar above a window's
   client area and popup menus with a drop shadow. Sizes and colors measured on screenshots of the
   original launcher (MenubarOptions.png, MenubarHelp.png). */

#pragma once

#include "Widget.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ui {

class Font;

// An item of a menu resource
struct MenuItem {
  std::string text; // & marks the mnemonic
  int id = 0;
  bool separator = false;
  bool grayed = false;
  std::vector<MenuItem> items; // the popup of a menu bar item
};

class PopupMenu : public Widget {
public:
  PopupMenu(std::vector<MenuItem> items, std::shared_ptr<Font> font);

  // TrackPopupMenu: opens in w with its top left at pos (client coordinates), moved to the left
  // and up of pos where it would not fit. done gets the chosen command, 0 when the menu closes
  // without one. The menu deletes itself afterwards.
  static void track(Window *w, Point pos, std::vector<MenuItem> items, std::shared_ptr<Font> font,
                    std::function<void(int id)> done);

  // The menu without its shadow
  Size menuSize() const { return {menu_w_, menu_h_}; }
  // An item's rectangle in the menu
  Rect itemRect(int index) const;
  // Opens in the window with the menu's top left at pos; presses on anchor do not close it
  void open(Window *w, Point pos, Widget *anchor, std::function<void()> on_closed);
  const std::vector<MenuItem> &items() const { return items_; }
  int selected() const { return selected_; }
  void select(int index);
  // The first item (a menu opened with the keyboard)
  void selectFirst();

  std::function<void(int id)> onCommand;         // an item was chosen; the menu is closed already
  std::function<void(int direction)> onNavigate; // Left (-1) or Right (+1): the next menu of the menu bar
  std::function<void()> onEscape;                // closed with Escape

  void paint(Canvas &c) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseLeave() override;
  bool keyDown(const KeyEvent &e) override;
  bool charInput(uint32_t cp) override;

private:
  int itemAt(Point p) const;
  void choose(int index);
  void step(int direction);
  void paintShadow(Canvas &c);

  std::vector<MenuItem> items_;
  std::shared_ptr<Font> font_;
  int selected_ = -1;
  int menu_w_ = 0, menu_h_ = 0;
};

// The menu bar of a window (Window::setMenuBar). Holds popups only, as the launcher's menu.
class MenuBar : public Widget {
public:
  MenuBar(std::vector<MenuItem> menus, std::shared_ptr<Font> font);
  ~MenuBar() override;

  // SM_CYMENU and the line below the bar
  static constexpr int HEIGHT = 20;

  std::function<void(int id)> onCommand;

  // Opens the popup of a menu bar item; select_first: opened with the keyboard
  void openMenu(int index, bool select_first);
  void closeMenu();
  int openIndex() const { return open_index_; }
  PopupMenu *openPopup() const { return popup_; }
  // The highlighted item (open, under the mouse or selected with the keyboard), -1 if none
  int hotItem() const { return hot_; }
  bool keyboardMode() const { return keyboard_mode_; }
  // The item's rectangle in the bar
  Rect itemRect(int index) const;
  // Leaves the menu mode of the keyboard (F10, Alt)
  void cancelMode();
  // Keys before the focus widget gets them: F10 and Alt enter the menu mode, which then uses the
  // arrows, Enter and Escape. True if the key was used.
  bool handleKey(const KeyEvent &e, bool down);
  // A character while in the keyboard's menu mode: the mnemonics of the bar. True if used.
  bool menuChar(uint32_t cp);
  // A mouse press anywhere in the window (cancels the keyboard's menu mode)
  void windowPressed();

  void paint(Canvas &c) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseLeave() override;

private:
  int itemAt(Point p) const;
  void setHot(int index);

  std::vector<MenuItem> menus_;
  std::shared_ptr<Font> font_;
  PopupMenu *popup_ = nullptr;
  int open_index_ = -1, hot_ = -1;
  bool keyboard_mode_ = false;
  bool alt_alone_ = false;
};

} // namespace ui
