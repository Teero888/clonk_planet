/* The tab control of comctl32 5 (class "SysTabControl32") in the classic look: tabs on top,
   one row or several (TCS_MULTILINE: the same number of tabs per row, stretched to the width, the
   selected tab's row next to the pane), owner drawn items (TCS_OWNERDRAWFIXED), images. The
   control paints only the tabs and the pane edge: the rest shows the parent's background.
   Measured on ScenarioPropertiesGame.png (owner drawn, Comic Sans) and the Options screenshots. */

#pragma once

#include "Control.h"

#include <functional>
#include <string>
#include <vector>

namespace ui {

class ImageList;

// Tab control styles
enum : uint32_t {
  TCS_MULTILINE = 0x200,
  TCS_FIXEDWIDTH = 0x400,
  TCS_RAGGEDRIGHT = 0x800,
  TCS_FOCUSONBUTTONDOWN = 0x1000,
  TCS_OWNERDRAWFIXED = 0x2000,
  TCS_FOCUSNEVER = 0x8000,
};

class TabControl : public Control {
public:
  TabControl(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP, uint32_t exstyle = 0);

  struct Item {
    std::string text;
    int image = -1;
    intptr_t data = 0;
  };
  // TCM_INSERTITEM at the end; returns the index
  int addItem(const std::string &text, int image = -1, intptr_t data = 0);
  void setItemText(int index, const std::string &text);
  int count() const { return (int)items_.size(); }
  const Item &item(int index) const { return items_[index]; }
  void clear();
  // TCM_SETIMAGELIST (not owned)
  void setImageList(const ImageList *list);
  const ImageList *imageList() const { return images_; }

  // TCM_GETCURSEL / TCM_SETCURSEL (no notifications)
  int curSel() const { return sel_; }
  void setCurSel(int index);

  // TCM_GETITEMRECT: the tab as laid out (the selected one is drawn 2 pixels larger)
  Rect itemRect(int index) const;
  int rowCount() const {
    relayout();
    return rows_cached_;
  }
  int tabHeight() const;
  // TCM_ADJUSTRECT(FALSE) on the client rectangle: the area inside the pane edge
  Rect displayRect() const;
  // TCM_ADJUSTRECT(TRUE): the control size for a page of this size (the rows depend on the width)
  Size sizeForPage(Size page) const;

  // TCN_SELCHANGING (true prevents the change) and TCN_SELCHANGE after a click or a key
  std::function<bool()> onSelChanging;
  std::function<void()> onSelChange;
  // WM_DRAWITEM of TCS_OWNERDRAWFIXED: the item rectangle (the selected one enlarged, the others
  // without their side edges), filled with the button face; the control draws the edges after
  std::function<void(Canvas &c, const Rect &item, int index, bool selected)> onDrawItem;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  bool keyDown(const KeyEvent &e) override;
  unsigned wantedKeys() const override;
  // TCN_SELCHANGE by the user: Ctrl+Tab of a property sheet
  void selectByUser(int index);

  // Tab at a point (local), -1 for none
  int hitTest(Point p) const;
  // The enlarged rectangle of the selected tab
  Rect selectedRect() const;
  // The pane's top edge (local y)
  int paneTop() const;

private:
  std::vector<Item> items_;
  const ImageList *images_ = nullptr;
  int sel_ = -1;
  struct Layout {
    int row = 0; // logical row
    int left = 0, right = 0;
  };
  mutable std::vector<Layout> layout_;
  mutable std::vector<int> row_order_; // distance of each logical row from the pane
  mutable int rows_cached_ = 1;
  // the layout for the current width, font and items (cheap: done on every use)
  void relayout() const;
  void bringRowToPane(int row) const;
  int naturalWidth(const Item &it) const;
  int rowsForWidth(int width) const;
  int visualRow(int row) const;
  void drawTab(Canvas &c, int index, bool selected);
};

} // namespace ui
