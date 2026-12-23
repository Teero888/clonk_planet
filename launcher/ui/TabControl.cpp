#include "TabControl.h"
#include "Theme.h"

#include "Canvas.h"
#include "ImageList.h"
#include "Window.h"

#include <algorithm>

namespace ui {

namespace {
constexpr int SELECTED_OFFSET = 2; // the selected tab is this much larger on the left, top, right
constexpr int H_PADDING = 6;       // text to the tab's sides
constexpr int IMAGE_GAP = 3;       // image to text
} // namespace

TabControl::TabControl(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {
  if (style & TCS_FOCUSNEVER)
    setFocusable(false);
}

int TabControl::addItem(const std::string &text, int image, intptr_t data) {
  items_.push_back({text, image, data});
  if (sel_ < 0)
    sel_ = 0;
  update();
  return (int)items_.size() - 1;
}

void TabControl::setItemText(int index, const std::string &text) {
  if (index >= 0 && index < count()) {
    items_[index].text = text;
    update();
  }
}

void TabControl::clear() {
  items_.clear();
  sel_ = -1;
  update();
}

void TabControl::setImageList(const ImageList *list) {
  images_ = list;
  update();
}

void TabControl::setCurSel(int index) {
  if (index < 0 || index >= count() || index == sel_)
    return;
  sel_ = index;
  relayout();
  bringRowToPane(layout_[sel_].row);
  update();
}

void TabControl::selectByUser(int index) {
  if (index < 0 || index >= count() || index == sel_)
    return;
  if (onSelChanging && onSelChanging())
    return;
  setCurSel(index);
  if (onSelChange)
    onSelChange();
}

int TabControl::tabHeight() const {
  // the font's cell and the padding; an image of the list needs its height and 3
  int h = font().height() + 5;
  if (images_)
    h = std::max(h, images_->height() + 3);
  return h;
}

int TabControl::naturalWidth(const Item &it) const {
  int w = font().textWidth(it.text) + 2 * H_PADDING;
  if (images_ && it.image >= 0)
    w += images_->width() + IMAGE_GAP;
  // at least six average characters (the "Game" tab of ScenarioPropertiesGame.png)
  return std::max(w, 6 * font().metrics().avg_char_width + 2 * H_PADDING);
}

int TabControl::rowsForWidth(int width) const {
  if (!(style() & TCS_MULTILINE))
    return 1;
  const int avail = width - 2 * SELECTED_OFFSET;
  int rows = 1, pos = 0;
  for (const Item &it : items_) {
    const int w = naturalWidth(it);
    if (pos > 0 && pos + w > avail)
      ++rows, pos = 0;
    pos += w;
  }
  return rows;
}

void TabControl::relayout() const {
  const int n = count();
  const int rows = n ? rowsForWidth(width()) : 1;
  rows_cached_ = rows;
  layout_.resize(n);
  // the same number of tabs per row, the first rows take the remainder
  const int per_row = n / rows, rem = n % rows;
  for (int i = 0, row = 0, cnt = 0; i < n; ++i, ++cnt) {
    if (cnt >= (row < rem ? per_row + 1 : per_row))
      ++row, cnt = 0;
    layout_[i].row = row;
  }
  // a new number of rows: in order, then the selected tab's row next to the pane
  if ((int)row_order_.size() != rows) {
    row_order_.resize(rows);
    for (int r = 0; r < rows; ++r)
      row_order_[r] = r;
    if (sel_ >= 0 && sel_ < n)
      bringRowToPane(layout_[sel_].row);
  }
  const int avail = width() - 2 * SELECTED_OFFSET;
  const bool justify = rows > 1 && !(style() & TCS_RAGGEDRIGHT);
  for (int first = 0; first < n;) {
    int last = first, sum = 0;
    while (last < n && layout_[last].row == layout_[first].row)
      sum += naturalWidth(items_[last++]);
    const int cnt = last - first;
    const int extra = justify ? (avail - sum) / cnt : 0, remainder = justify ? (avail - sum) % cnt : 0;
    int x = SELECTED_OFFSET;
    for (int i = first; i < last; ++i) {
      int w = naturalWidth(items_[i]) + extra;
      if (i == last - 1)
        w += remainder;
      layout_[i].left = x;
      layout_[i].right = x + w;
      x += w;
    }
    first = last;
  }
}

void TabControl::bringRowToPane(int row) const {
  if (row < 0 || row >= (int)row_order_.size())
    return;
  // the rows in front of it move back by one
  const int dist = row_order_[row];
  if (dist == 0)
    return;
  for (int &d : row_order_)
    d = d == dist ? 0 : (d < dist ? d + 1 : d);
}

int TabControl::visualRow(int row) const {
  const int dist = row < (int)row_order_.size() ? row_order_[row] : 0;
  return rows_cached_ - 1 - dist;
}

Rect TabControl::itemRect(int index) const {
  relayout();
  if (index < 0 || index >= count())
    return {};
  const Layout &l = layout_[index];
  const int top = SELECTED_OFFSET + visualRow(l.row) * tabHeight();
  return Rect(l.left, top, l.right, top + tabHeight());
}

int TabControl::paneTop() const {
  relayout();
  return SELECTED_OFFSET + rows_cached_ * tabHeight();
}

Rect TabControl::selectedRect() const {
  const Rect r = itemRect(sel_);
  if (r.empty())
    return r;
  // over the pane's top edge
  return Rect(r.left - SELECTED_OFFSET, r.top - SELECTED_OFFSET, r.right + SELECTED_OFFSET, paneTop() + 2);
}

Rect TabControl::displayRect() const { return Rect(4, paneTop() + 2, width() - 4, height() - 4); }

Size TabControl::sizeForPage(Size page) const {
  const int w = page.w + 8;
  const int rows = count() ? rowsForWidth(w) : 1;
  return {w, SELECTED_OFFSET + rows * tabHeight() + 2 + page.h + 4};
}

int TabControl::hitTest(Point p) const {
  // the selected tab lies on top
  if (sel_ >= 0 && selectedRect().contains(p) && p.y < paneTop())
    return sel_;
  for (int i = 0; i < count(); ++i)
    if (itemRect(i).contains(p))
      return i;
  return -1;
}

void TabControl::drawTab(Canvas &c, int index, bool selected) {
  const Rect r = selected ? selectedRect() : itemRect(index);
  const int L = r.left, R = r.right - 1, T = r.top;
  // the side edges reach the pane line (the selected tab's interior goes a row further)
  const int B = selected ? paneTop() : r.bottom - 1;
  const Point corners[6] = {{L, T}, {L + 1, T}, {L, T + 1}, {R - 1, T}, {R, T}, {R, T + 1}};
  Color behind[6];
  for (int i = 0; i < 6; i++)
    behind[i] = themed() && c.clipRect().contains(corners[i]) ? c.pixelAt(corners[i].x, corners[i].y) : sysColor(COLOR_BTNFACE);
  c.fill(r, sysColor(COLOR_BTNFACE));
  if (style() & TCS_OWNERDRAWFIXED) {
    // DRAWITEMSTRUCT.rcItem: the enlarged selected tab, the others without their side edges
    // (the stretched marble of ScenarioPropertiesGame.png)
    if (onDrawItem)
      onDrawItem(c, selected ? r : Rect(r.left + 2, r.top, r.right - 2, r.bottom), index, selected);
  } else {
    // image and text centred (TAB_DrawItemInterior)
    const Item &it = items_[index];
    const bool image = images_ && it.image >= 0;
    const int text_w = font().textWidth(it.text);
    const int content_w = text_w + (image ? images_->width() + H_PADDING : 0);
    int x = L + (R - L + 1 - content_w + 1) / 2;
    const int y = selected ? T + SELECTED_OFFSET : T;
    if (image) {
      images_->draw(c, it.image, x, y + 2);
      x += images_->width() + H_PADDING;
    }
    const int row_h = images_ ? images_->height() : font().height();
    Rect tr(x, y + 3, x + text_w + 2, y + 3 + row_h);
    c.drawText(font(), it.text, tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX,
               isEnabled() ? textColor(sysColor(COLOR_BTNTEXT)) : sysColor(COLOR_GRAYTEXT));
  }
  // the cut corners in the button face; left and top: highlight outside, light inside (the
  // selected tab's down to the pane's inner line); right: dark shadow outside, shadow inside
  for (int i = 0; i < 6; i++)
    c.pixel(corners[i].x, corners[i].y, behind[i]);
  // over the pane's left edge a row further (ScenarioPropertiesGame.png, not in ..Equipment.png)
  const int BL = selected && L == 0 ? B + 1 : B;
  // over the pane's right edge as well, to its shadow
  const int BR = selected && R == width() - 1 ? B + 1 : B;
  c.vline(L, T + 2, BL + 1, sysColor(COLOR_BTNHIGHLIGHT));
  c.vline(L + 1, T + 2, BL + 1, sysColor(COLOR_3DLIGHT));
  c.pixel(L + 1, T + 1, sysColor(COLOR_BTNHIGHLIGHT));
  c.hline(L + 2, R - 1, T, sysColor(COLOR_BTNHIGHLIGHT));
  c.hline(L + 2, R - 1, T + 1, sysColor(COLOR_3DLIGHT));
  c.pixel(R - 1, T + 1, sysColor(COLOR_3DDKSHADOW));
  c.vline(R - 1, T + 2, BR + 1, sysColor(COLOR_BTNSHADOW));
  c.vline(R, T + 2, BR + 1, sysColor(COLOR_3DDKSHADOW));
  if (selected && hasFocus())
    // the DC keeps the button face as background, owner drawn or not (ScenarioPropertiesGame.png)
    c.focusRect(r.inflated(-3, -3), rgb(0, 0, 0), sysColor(COLOR_BTNFACE));
}

void TabControl::paintClient(Canvas &c, const Rect &) {
  // the pane: DrawEdge(EDGE_RAISED, BF_SOFT)
  const int top = paneTop();
  c.edge(Rect(0, top, width(), height()), EDGE_RAISED, BF_RECT | BF_SOFT);
  // the rows from the farthest, the selected tab last
  for (int v = 0; v < rows_cached_; ++v)
    for (int i = 0; i < count(); ++i)
      if (i != sel_ && visualRow(layout_[i].row) == v)
        drawTab(c, i, false);
  if (sel_ >= 0)
    drawTab(c, sel_, true);
}

void TabControl::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  const int i = hitTest(e.pos);
  if (i < 0)
    return;
  if (focusable() && (i == sel_ || (style() & TCS_FOCUSONBUTTONDOWN) || hasFocus()))
    setFocus();
  selectByUser(i);
}

unsigned TabControl::wantedKeys() const { return WANT_ARROWS; }

bool TabControl::keyDown(const KeyEvent &e) {
  if (e.mods & (MOD_CONTROL | MOD_ALT))
    return false;
  if (e.key == VK_LEFT || e.key == VK_UP) {
    selectByUser(sel_ - 1);
    return true;
  }
  if (e.key == VK_RIGHT || e.key == VK_DOWN) {
    selectByUser(sel_ + 1);
    return true;
  }
  if (e.key == VK_HOME) {
    selectByUser(0);
    return true;
  }
  if (e.key == VK_END) {
    selectByUser(count() - 1);
    return true;
  }
  return false;
}

} // namespace ui
