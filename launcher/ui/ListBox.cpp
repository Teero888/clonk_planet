#include "ListBox.h"

#include "Canvas.h"
#include "ScrollBar.h"
#include "Window.h"

#include <algorithm>

namespace ui {

namespace {
constexpr int WHEEL_LINES = 3; // SPI_GETWHEELSCROLLLINES

std::string lowerCase(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c = char(c - 'A' + 'a');
  return s;
}
} // namespace

ListBox::ListBox(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {}

int ListBox::addString(const std::string &text, intptr_t data) {
  int index = count();
  if (style() & LBS_SORT) {
    // LISTBOX_FindStringPos: case insensitive (lstrcmpi)
    const std::string key = lowerCase(text);
    index = (int)(std::upper_bound(items_.begin(), items_.end(), key,
                                   [](const std::string &k, const Item &i) { return k < lowerCase(i.text); }) -
                  items_.begin());
  }
  return insertString(index, text, data);
}

int ListBox::insertString(int index, const std::string &text, intptr_t data) {
  if (index < 0 || index > count())
    index = count();
  items_.insert(items_.begin() + index, {text, data});
  if (sel_ >= index)
    sel_++;
  if (caret_ >= index && count() > 1)
    caret_++;
  updateScrollBar();
  update();
  return index;
}

bool ListBox::deleteString(int index) {
  if (index < 0 || index >= count())
    return false;
  items_.erase(items_.begin() + index);
  if (sel_ == index)
    sel_ = -1;
  else if (sel_ > index)
    sel_--;
  if (caret_ > index || caret_ >= count())
    caret_ = std::max(0, caret_ - 1);
  top_ = std::clamp(top_, 0, maxTop());
  updateScrollBar();
  update();
  return true;
}

void ListBox::resetContent() {
  items_.clear();
  sel_ = -1;
  caret_ = top_ = 0;
  updateScrollBar();
  update();
}

std::string ListBox::itemText(int index) const { return index >= 0 && index < count() ? items_[index].text : std::string(); }

void ListBox::setItemText(int index, const std::string &text) {
  if (index >= 0 && index < count()) {
    items_[index].text = text;
    update();
  }
}

intptr_t ListBox::itemData(int index) const { return index >= 0 && index < count() ? items_[index].data : LB_ERR; }

void ListBox::setItemData(int index, intptr_t data) {
  if (index >= 0 && index < count())
    items_[index].data = data;
}

int ListBox::findString(const std::string &prefix, int start) const {
  const std::string p = lowerCase(prefix);
  for (int n = 0; n < count(); n++) {
    const int i = (start + 1 + n) % count();
    if (lowerCase(items_[i].text).compare(0, p.size(), p) == 0)
      return i;
  }
  return LB_ERR;
}

int ListBox::findStringExact(const std::string &text, int start) const {
  const std::string t = lowerCase(text);
  for (int n = 0; n < count(); n++) {
    const int i = (start + 1 + n) % count();
    if (lowerCase(items_[i].text) == t)
      return i;
  }
  return LB_ERR;
}

void ListBox::setCurSel(int index) {
  if (index < -1 || index >= count())
    index = -1;
  sel_ = index;
  if (index >= 0) {
    caret_ = index;
    ensureVisible(index);
  }
  update();
}

void ListBox::selectByUser(int index) {
  if (index < 0 || index >= count())
    return;
  caret_ = index;
  ensureVisible(index);
  if (sel_ != index) {
    sel_ = index;
    update();
    if (style() & LBS_NOTIFY)
      notify(LBN_SELCHANGE);
  } else {
    update();
  }
}

void ListBox::setTopIndex(int index) { scrollTo(index); }

void ListBox::setItemHeight(int h) {
  item_height_ = h;
  updateScrollBar();
  update();
}

int ListBox::itemHeight() const { return item_height_ > 0 ? item_height_ : font().height(); }

Rect ListBox::itemRect(int index) const {
  const Rect c = clientRect();
  const int h = itemHeight();
  return Rect(0, (index - top_) * h, c.width(), (index - top_ + 1) * h);
}

int ListBox::itemFromPoint(Point p) const {
  const int h = itemHeight();
  if (h <= 0 || p.y < 0)
    return -1;
  const int i = top_ + p.y / h;
  return i < count() ? i : -1;
}

int ListBox::visibleCount() const {
  const int h = itemHeight();
  return h > 0 ? std::max(1, clientRect().height() / h) : 1;
}

int ListBox::maxTop() const { return std::max(0, count() - visibleCount()); }

void ListBox::scrollTo(int top) {
  top = std::clamp(top, 0, maxTop());
  if (top == top_)
    return;
  top_ = top;
  setScrollPos(SB_VERT, top_);
  update();
}

void ListBox::ensureVisible(int index) {
  if (index < top_)
    scrollTo(index);
  else if (index >= top_ + visibleCount())
    scrollTo(index - visibleCount() + 1);
}

void ListBox::updateScrollBar() {
  if (in_layout_ || !(style() & WS_VSCROLL))
    return;
  in_layout_ = true;
  // the page in whole items of the client area without the bar, then with it
  const int h = itemHeight();
  const int H = std::max(0, height() - 2 * borderWidth());
  ScrollInfo info;
  info.min = 0;
  info.max = count() - 1;
  info.page = h > 0 ? std::max(1, H / h) : 1;
  info.pos = top_;
  setScrollInfo(SB_VERT, info, style() & LBS_DISABLENOSCROLL);
  top_ = std::clamp(top_, 0, maxTop());
  setScrollPos(SB_VERT, top_);
  in_layout_ = false;
}

void ListBox::resized() {
  updateScrollBar();
  Control::resized();
}

void ListBox::scrolled(int bar, int code, int pos) {
  if (bar != SB_VERT)
    return;
  const int page = visibleCount();
  switch (code) {
  case SB_LINEUP: scrollTo(top_ - 1); break;
  case SB_LINEDOWN: scrollTo(top_ + 1); break;
  case SB_PAGEUP: scrollTo(top_ - page); break;
  case SB_PAGEDOWN: scrollTo(top_ + page); break;
  case SB_THUMBTRACK:
  case SB_THUMBPOSITION: scrollTo(pos); break;
  case SB_TOP: scrollTo(0); break;
  case SB_BOTTOM: scrollTo(maxTop()); break;
  default: break;
  }
}

void ListBox::paintClient(Canvas &c, const Rect &client) {
  const bool enabled = isEnabled();
  erase(c, client, sysColor(COLOR_WINDOW));
  const int h = itemHeight();
  const bool focus = hasFocus() && !combo_list_;
  for (int i = top_; i < count(); i++) {
    const Rect r = itemRect(i);
    if (r.top >= client.bottom)
      break;
    const bool selected = i == sel_;
    if (onDrawItem && (style() & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE))) {
      onDrawItem(c, r, i, selected, focus && i == caret_);
      continue;
    }
    // LISTBOX_PaintItem: ExtTextOut(ETO_OPAQUE | ETO_CLIPPED) at left + 1
    Color fg = textColor(sysColor(COLOR_WINDOWTEXT));
    if (selected) {
      c.fill(r, sysColor(COLOR_HIGHLIGHT));
      fg = sysColor(COLOR_HIGHLIGHTTEXT);
    }
    if (!enabled)
      fg = sysColor(COLOR_GRAYTEXT);
    const auto state = c.save();
    c.clip(r);
    c.text(font(), r.left + 1, r.top, items_[i].text, fg);
    c.restore(state);
    if (focus && i == caret_)
      c.focusRect(r, sysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT),
                  sysColor(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
  }
  // an empty list box with the focus frames the first line
  if (focus && count() == 0)
    c.focusRect(Rect(0, 0, client.width(), h), sysColor(COLOR_WINDOWTEXT), sysColor(COLOR_WINDOW));
}

void ListBox::trackTo(Point p) {
  const Rect c = clientRect();
  const int local_y = p.y;
  int i = itemFromPoint({p.x, std::clamp(local_y, 0, std::max(0, c.height() - 1))});
  if (i < 0)
    i = count() - 1;
  if (i < 0)
    return;
  if (combo_list_) {
    // the selection follows the mouse without notifying
    if (p.x >= 0 && p.x < c.width() && local_y >= 0 && local_y < c.height() && sel_ != i) {
      sel_ = caret_ = i;
      update();
    }
    return;
  }
  selectByUser(i);
}

void ListBox::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  if (!combo_list_)
    setFocus();
  tracking_ = true;
  last_mouse_ = e.pos;
  trackTo(e.pos);
  // scrolls while the mouse is held above or below the items
  stopTimer();
  scroll_timer_ = App::startTimer(100, [this] {
    if (!tracking_)
      return;
    const int H = clientRect().height();
    if (last_mouse_.y < 0)
      scrollTo(top_ - 1);
    else if (last_mouse_.y >= H)
      scrollTo(top_ + 1);
    else
      return;
    trackTo({last_mouse_.x, std::clamp(last_mouse_.y, 0, H - 1)});
  });
}

void ListBox::mouseDoubleClick(const MouseEvent &e) {
  mouseDown(e);
  if (!combo_list_ && e.button == MouseButton::Left && itemFromPoint(e.pos) >= 0 && (style() & LBS_NOTIFY))
    notify(LBN_DBLCLK);
}

void ListBox::mouseMove(const MouseEvent &e) {
  last_mouse_ = e.pos;
  if (tracking_ || combo_list_)
    trackTo(e.pos);
}

void ListBox::mouseUp(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  const bool was = tracking_;
  tracking_ = false;
  stopTimer();
  if (combo_list_ && onPick) {
    const Rect c = clientRect();
    const bool inside = e.pos.x >= 0 && e.pos.x < c.width() && e.pos.y >= 0 && e.pos.y < c.height();
    if (was || inside)
      onPick(inside ? itemFromPoint(e.pos) : -1);
  }
}

void ListBox::captureLost() {
  tracking_ = false;
  stopTimer();
}

void ListBox::stopTimer() {
  if (scroll_timer_)
    App::stopTimer(scroll_timer_);
  scroll_timer_ = 0;
}

void ListBox::mouseWheel(Point, int delta) {
  wheel_rest_ += delta;
  const int lines = WHEEL_LINES * wheel_rest_ / 120;
  if (lines) {
    wheel_rest_ -= lines * 120 / WHEEL_LINES;
    scrollTo(top_ - lines);
  }
}

bool ListBox::keyDown(const KeyEvent &e) {
  if (count() == 0)
    return false;
  const int page = visibleCount();
  int i = caret_;
  switch (e.key) {
  case VK_UP:
  case VK_LEFT: i = caret_ - 1; break;
  case VK_DOWN:
  case VK_RIGHT: i = sel_ < 0 ? 0 : caret_ + 1; break;
  case VK_PRIOR: i = caret_ > top_ ? top_ : caret_ - (page - 1); break;
  case VK_NEXT: i = caret_ < top_ + page - 1 ? top_ + page - 1 : caret_ + (page - 1); break;
  case VK_HOME: i = 0; break;
  case VK_END: i = count() - 1; break;
  default: return false;
  }
  selectByUser(std::clamp(i, 0, count() - 1));
  return true;
}

bool ListBox::charInput(uint32_t c) {
  if (c < 0x20 || c >= 0x80 || count() == 0)
    return false;
  // LISTBOX_HandleChar: the next item beginning with the character
  const int i = findString(std::string(1, (char)c), caret_);
  if (i >= 0)
    selectByUser(i);
  return true;
}

void ListBox::focusIn() {
  update();
  if (style() & LBS_NOTIFY)
    notify(LBN_SETFOCUS);
}

void ListBox::focusOut() {
  update();
  if (style() & LBS_NOTIFY)
    notify(LBN_KILLFOCUS);
}

} // namespace ui
