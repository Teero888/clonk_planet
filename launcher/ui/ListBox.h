/* The list box of user32 (class "ListBox"), single selection: items of one line in the font's
   height, the selection in the highlight colors, the caret item framed by a focus rectangle,
   a vertical scroll bar with WS_VSCROLL while the items do not fit. The drop-down list of a
   combo box ("ComboLBox") is one too, with the selection following the mouse. */

#pragma once

#include "Control.h"

#include <cstdint>

namespace ui {

// List box styles
enum : uint32_t {
  LBS_NOTIFY = 0x1,
  LBS_SORT = 0x2,
  LBS_NOREDRAW = 0x4,
  LBS_MULTIPLESEL = 0x8,
  LBS_OWNERDRAWFIXED = 0x10,
  LBS_OWNERDRAWVARIABLE = 0x20,
  LBS_HASSTRINGS = 0x40,
  LBS_USETABSTOPS = 0x80,
  LBS_NOINTEGRALHEIGHT = 0x100,
  LBS_MULTICOLUMN = 0x200,
  LBS_WANTKEYBOARDINPUT = 0x400,
  LBS_EXTENDEDSEL = 0x800,
  LBS_DISABLENOSCROLL = 0x1000,
  LBS_NODATA = 0x2000,
  LBS_NOSEL = 0x4000,
};

// Notifications (with LBS_NOTIFY)
enum : int { LBN_ERRSPACE = -2, LBN_SELCHANGE = 1, LBN_DBLCLK = 2, LBN_SELCANCEL = 3, LBN_SETFOCUS = 4, LBN_KILLFOCUS = 5 };

constexpr int LB_ERR = -1;

class ListBox : public Control {
public:
  ListBox(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_BORDER | LBS_NOTIFY,
          uint32_t exstyle = WS_EX_CLIENTEDGE);

  // LB_ADDSTRING (sorted with LBS_SORT), LB_INSERTSTRING (-1: at the end), LB_DELETESTRING,
  // LB_RESETCONTENT
  int addString(const std::string &text, intptr_t data = 0);
  int insertString(int index, const std::string &text, intptr_t data = 0);
  bool deleteString(int index);
  void resetContent();
  int count() const { return (int)items_.size(); }
  std::string itemText(int index) const;
  void setItemText(int index, const std::string &text);
  intptr_t itemData(int index) const;
  void setItemData(int index, intptr_t data);
  // LB_FINDSTRING: the first item from after start (wrapping) beginning with prefix, case
  // insensitive; LB_FINDSTRINGEXACT the whole text
  int findString(const std::string &prefix, int start = -1) const;
  int findStringExact(const std::string &text, int start = -1) const;

  // LB_SETCURSEL (no notification; -1 none, scrolled into view), LB_GETCURSEL
  void setCurSel(int index);
  int curSel() const { return sel_; }
  int caretIndex() const { return caret_; }
  // LB_SETTOPINDEX
  void setTopIndex(int index);
  int topIndex() const { return top_; }
  // LB_SETITEMHEIGHT (the font's height by default)
  void setItemHeight(int h);
  int itemHeight() const;
  // LB_GETITEMRECT (client coordinates), LB_ITEMFROMPOINT (-1 below the items)
  Rect itemRect(int index) const;
  int itemFromPoint(Point p) const;
  int visibleCount() const; // whole items in the client area

  // The drop-down list of a combo box: the selection follows the mouse, a release picks
  void setComboList(bool on) { combo_list_ = on; }
  std::function<void(int index)> onPick; // the combo list: an item was clicked (-1 outside)
  // the combo list takes over a press that began on the combo box (the mouse capture moves here)
  void beginTracking() { tracking_ = true; }

  // Owner draw (LBS_OWNERDRAWFIXED): rcItem in client coordinates
  std::function<void(Canvas &c, const Rect &r, int index, bool selected, bool focus)> onDrawItem;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseWheel(Point p, int delta) override;
  bool keyDown(const KeyEvent &e) override;
  bool charInput(uint32_t c) override;
  unsigned wantedKeys() const override { return WANT_ARROWS | WANT_CHARS; }
  void focusIn() override;
  void focusOut() override;
  void resized() override;
  void scrolled(int bar, int code, int pos) override;
  void captureLost() override;

  // Selects as the user does: the caret, scrolled into view, LBN_SELCHANGE
  void selectByUser(int index);

private:
  struct Item {
    std::string text;
    intptr_t data = 0;
  };
  std::vector<Item> items_;
  int sel_ = -1, caret_ = 0, top_ = 0, item_height_ = 0;
  bool tracking_ = false, combo_list_ = false, in_layout_ = false;
  int wheel_rest_ = 0, scroll_timer_ = 0;
  Point last_mouse_;
  void ensureVisible(int index);
  void scrollTo(int top);
  int maxTop() const;
  void updateScrollBar();
  void trackTo(Point p);
  void stopTimer();
};

} // namespace ui
