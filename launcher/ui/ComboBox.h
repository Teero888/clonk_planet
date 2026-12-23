/* The combo box of user32 (class "ComboBox"), drop-down types, classic look: a sunken frame,
   the text area (an edit with CBS_DROPDOWN, the selected item with CBS_DROPDOWNLIST) and the
   scroll arrow button of SM_CXVSCROLL width; the list is a ListBox in the window's popup layer,
   with a black frame, below the control (above it where it would not fit). Geometry after Wine's
   CBCalcPlacement: the control is 13/8 of the font height high, the template's height is the
   height with the list dropped. */

#pragma once

#include "ListBox.h"

#include <memory>

namespace ui {

class Edit;

enum : uint32_t {
  CBS_SIMPLE = 0x1,
  CBS_DROPDOWN = 0x2,
  CBS_DROPDOWNLIST = 0x3,
  CBS_OWNERDRAWFIXED = 0x10,
  CBS_OWNERDRAWVARIABLE = 0x20,
  CBS_AUTOHSCROLL = 0x40,
  CBS_OEMCONVERT = 0x80,
  CBS_SORT = 0x100,
  CBS_HASSTRINGS = 0x200,
  CBS_NOINTEGRALHEIGHT = 0x400,
  CBS_DISABLENOSCROLL = 0x800,
};

enum : int {
  CBN_SELCHANGE = 1,
  CBN_DBLCLK = 2,
  CBN_SETFOCUS = 3,
  CBN_KILLFOCUS = 4,
  CBN_EDITCHANGE = 5,
  CBN_EDITUPDATE = 6,
  CBN_DROPDOWN = 7,
  CBN_CLOSEUP = 8,
  CBN_SELENDOK = 9,
  CBN_SELENDCANCEL = 10,
};

class ComboBox : public Control {
public:
  ComboBox(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, uint32_t exstyle = 0);
  ~ComboBox() override;

  uint32_t type() const { return style() & 3; }

  // A height other than the control's (the template's) is the height with the list dropped; the
  // control keeps the height of its text area
  int droppedHeight() const { return dropped_height_; }
  int controlHeight() const;
  // CB_SETITEMHEIGHT for the text area and the list (owner drawn items)
  void setItemHeight(int height);
  // after a font change: the control's height and the edit
  void relayout();

  // CB_ADDSTRING, CB_INSERTSTRING, CB_DELETESTRING, CB_RESETCONTENT, CB_GETCOUNT, CB_GETLBTEXT,
  // CB_SETITEMDATA, CB_FINDSTRING, CB_FINDSTRINGEXACT
  int addString(const std::string &text, intptr_t data = 0) { return list_->addString(text, data); }
  int insertString(int index, const std::string &text, intptr_t data = 0) { return list_->insertString(index, text, data); }
  bool deleteString(int index);
  void resetContent();
  int count() const { return list_->count(); }
  std::string itemText(int index) const { return list_->itemText(index); }
  intptr_t itemData(int index) const { return list_->itemData(index); }
  void setItemData(int index, intptr_t data) { list_->setItemData(index, data); }
  int findString(const std::string &prefix, int start = -1) const { return list_->findString(prefix, start); }
  int findStringExact(const std::string &text, int start = -1) const { return list_->findStringExact(text, start); }

  // CB_SETCURSEL: the selection and the text (no notification); CB_GETCURSEL
  void setCurSel(int index);
  int curSel() const { return list_->curSel(); }
  // WM_SETTEXT: the edit's text (CBS_DROPDOWN)
  void setText(const std::string &text) override;
  std::string currentText() const;
  // CB_LIMITTEXT
  void setLimitText(int chars);
  Edit *edit() const { return edit_; }
  ListBox *list() const { return list_; }

  // CB_SHOWDROPDOWN
  void showDropDown(bool show);
  bool droppedDown() const { return dropped_; }

  // Owner draw: the items in the list, and the selected one in the text area (edit true)
  std::function<void(Canvas &c, const Rect &r, int index, bool selected, bool focus, bool edit)> onDrawItem;

  Rect buttonRect() const;
  Rect textRect() const;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override { mouseDown(e); }
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseWheel(Point p, int delta) override;
  bool keyDown(const KeyEvent &e) override;
  bool charInput(uint32_t c) override;
  unsigned wantedKeys() const override;
  void focusIn() override;
  void focusOut() override;
  void captureLost() override;
  void enabledChanged() override;
  void resized() override;
  void fontChanged() override { relayout(); }

  // the keys of the combo box (from the edit too)
  bool comboKey(const KeyEvent &e);
  unsigned comboWantedKeys() const;

private:
  ListBox *list_ = nullptr; // in the popup layer while dropped, owned here
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  Edit *edit_ = nullptr;
  int dropped_height_ = 0, item_height_ = 0;
  bool dropped_ = false, button_down_ = false, button_hot_ = false, tracking_ = false;
  void select(int index, bool notify_change); // the user's choice from the list or the keys
  void closeUp(bool ok);
  void updateEditFromList();
  int textHeight() const;
};

} // namespace ui
