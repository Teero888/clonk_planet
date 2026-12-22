/* The list view of comctl32 version 5 (SysListView32): the icon, report and list views with single
   or multiple selection. Only the label of an item is highlighted. The report view has a header
   with clickable, resizable columns. */

#pragma once

#include "Control.h"
#include "ImageList.h"

#include <string>
#include <vector>

namespace ui {

// List view styles
enum : uint32_t {
  LVS_ICON = 0x0,
  LVS_REPORT = 0x1,
  LVS_SMALLICON = 0x2,
  LVS_LIST = 0x3,
  LVS_TYPEMASK = 0x3,
  LVS_SINGLESEL = 0x4,
  LVS_SHOWSELALWAYS = 0x8,
  LVS_SORTASCENDING = 0x10,
  LVS_SORTDESCENDING = 0x20,
  LVS_NOCOLUMNHEADER = 0x4000,
  LVS_NOSORTHEADER = 0x8000,
};

class ListView : public Control {
public:
  ListView(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_LIST, uint32_t exstyle = WS_EX_CLIENTEDGE);

  uint32_t view() const { return style() & LVS_TYPEMASK; }
  void setStyle(uint32_t style) override;

  // LVM_SETIMAGELIST: large icons for the icon view, small ones for the others, state images.
  // Not owned.
  void setImageList(const ImageList *normal, const ImageList *small_icons);
  void setStateImageList(const ImageList *states);

  // LVM_INSERTCOLUMN
  int addColumn(const std::string &text, int width = 0);
  void setColumnWidth(int column, int width);
  int columnWidth(int column) const { return columns_[column].width; }
  // LVSCW_AUTOSIZE_USEHEADER
  void autoSizeColumn(int column);
  int columnCount() const { return (int)columns_.size(); }

  // LVM_INSERTITEM (index -1: at the end); the texts of the columns. Returns the index.
  int insertItem(int index, const std::vector<std::string> &texts, int image = -1, intptr_t data = 0);
  int addItem(const std::string &text, int image = -1, intptr_t data = 0) { return insertItem(-1, {text}, image, data); }
  void setStateImage(int index, int image); // 1 based, 0 for none
  void deleteItem(int index);
  void deleteAll();
  int count() const { return (int)items_.size(); }
  const std::string &itemText(int index, int column = 0) const;
  intptr_t itemData(int index) const { return items_[index].data; }

  // Selection (LVIS_SELECTED, LVIS_FOCUSED)
  bool isSelected(int index) const { return items_[index].selected; }
  void setSelected(int index, bool on);
  void clearSelection();
  int focusedItem() const { return focused_; }
  void setFocusedItem(int index);
  int firstSelected() const;
  std::vector<int> selection() const;
  void ensureVisible(int index);

  // LVM_HITTEST at a client point: the item under its icon or label, -1 for none
  int hitTest(Point client) const;
  // LVM_GETITEMRECT(LVIR_BOUNDS / LVIR_LABEL) in client coordinates
  Rect itemRect(int index) const;
  Rect labelRect(int index) const;
  int headerHeight() const;

  std::function<void()> onSelChanged;           // LVN_ITEMCHANGED of a selection
  std::function<void(int index)> onDoubleClick; // NM_DBLCLK, -1 outside of the items
  std::function<void(int column)> onColumnClick;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseWheel(Point p, int delta) override;
  void captureLost() override;
  bool keyDown(const KeyEvent &e) override;
  bool charInput(uint32_t c) override;
  unsigned wantedKeys() const override { return WANT_ARROWS | WANT_CHARS; }
  void resized() override;
  void scrolled(int bar, int code, int pos) override;
  Cursor cursor() const override { return header_cursor_ ? Cursor::SizeWE : Control::cursor(); }

private:
  struct Item {
    std::vector<std::string> texts;
    int image = -1, state = 0;
    intptr_t data = 0;
    bool selected = false;
  };
  struct Column {
    std::string text;
    int width = 0;
  };
  const ImageList *images() const { return view() == LVS_ICON ? large_ : small_; }
  Size cell() const;     // of an item (icon and list view), or the row
  int perLine() const;   // icon view: items in a row; list view: rows in a column
  Size contentSize() const;
  Size viewSize() const; // the client area below the header
  Rect cellRect(int index) const;
  std::vector<std::string> iconLabel(int index) const; // the wrapped lines
  Rect iconRect(int index) const;
  void updateScrollBars();
  void scrollTo(Point p);
  Size lineStep() const;
  void moveFocus(int index, unsigned mods);
  void clickSelect(int index, unsigned mods);
  void selectionChanged();
  void drawHeader(Canvas &c, const Rect &client);
  int dividerAt(Point client) const; // the column whose right edge is near
  int columnAt(Point client) const;

  std::vector<Item> items_;
  std::vector<Column> columns_;
  const ImageList *large_ = nullptr, *small_ = nullptr, *states_ = nullptr;
  int focused_ = -1, anchor_ = -1;
  Point scroll_;
  bool in_layout_ = false;
  int wheel_rest_ = 0;
  // rubber band selection
  bool band_ = false;
  Point band_from_, band_to_; // content coordinates
  std::vector<bool> band_base_;
  Rect bandRect() const;
  // header
  int pressed_column_ = -1, sizing_column_ = -1, sizing_offset_ = 0;
  bool header_pressed_ = false, header_cursor_ = false;
  std::string search_;
  double search_time_ = -10;
};

} // namespace ui
