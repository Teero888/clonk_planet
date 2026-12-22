#include "ListView.h"
#include "Theme.h"

#include "Canvas.h"
#include "ScrollBar.h"
#include "Window.h"

#include <algorithm>

namespace ui {

namespace {
// measured on ObjectSelectionSymbols.png / ObjectSelectionDetails.png / New.png
constexpr int ICON_SPACING = 75;
constexpr int ICON_TOP = 2;       // the icon in its cell
constexpr int LABEL_GAP = 4;      // icon to label (icon view)
constexpr int LABEL_PADDING = 2;  // around the text (icon view)
constexpr int REPORT_ICON_X = 2;  // the icon in report view (list view: at the left edge)
constexpr int REPORT_TOP = 2;     // between the header and the first row
constexpr int SUBITEM_PADDING = 6;
constexpr int DIVIDER_GRAB = 5;

std::string lowerCase(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c = char(c - 'A' + 'a');
  return s;
}
} // namespace

ListView::ListView(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {}

void ListView::setStyle(uint32_t style) {
  const bool view_changed = (style & LVS_TYPEMASK) != view();
  Control::setStyle(style);
  if (view_changed)
    scroll_ = {};
  updateScrollBars();
  update();
}

void ListView::setImageList(const ImageList *normal, const ImageList *small_icons) {
  large_ = normal;
  small_ = small_icons;
  updateScrollBars();
  update();
}

void ListView::setStateImageList(const ImageList *states) {
  states_ = states;
  update();
}

int ListView::addColumn(const std::string &text, int width) {
  columns_.push_back({text, width});
  updateScrollBars();
  update();
  return columnCount() - 1;
}

void ListView::setColumnWidth(int column, int width) {
  columns_[column].width = std::max(0, width);
  updateScrollBars();
  update();
}

void ListView::autoSizeColumn(int column) {
  const int icon = column == 0 && small_ ? REPORT_ICON_X + small_->width() + 6 : 2 * SUBITEM_PADDING;
  int w = font().textWidth(columns_[column].text) + 2 * SUBITEM_PADDING;
  for (int i = 0; i < count(); i++)
    w = std::max(w, font().textWidth(itemText(i, column)) + icon);
  setColumnWidth(column, w);
}

int ListView::insertItem(int index, const std::vector<std::string> &texts, int image, intptr_t data) {
  Item item;
  item.texts = texts;
  item.image = image;
  item.data = data;
  if (style() & (LVS_SORTASCENDING | LVS_SORTDESCENDING)) {
    const std::string key = texts.empty() ? std::string() : lowerCase(texts[0]);
    index = 0;
    while (index < count()) {
      const int r = key.compare(lowerCase(itemText(index)));
      if ((style() & LVS_SORTASCENDING) ? r < 0 : r > 0)
        break;
      index++;
    }
  }
  if (index < 0 || index > count())
    index = count();
  items_.insert(items_.begin() + index, std::move(item));
  if (focused_ >= index)
    focused_++;
  if (anchor_ >= index)
    anchor_++;
  updateScrollBars();
  update();
  return index;
}

void ListView::setStateImage(int index, int image) {
  items_[index].state = image;
  update();
}

void ListView::deleteItem(int index) {
  if (index < 0 || index >= count())
    return;
  items_.erase(items_.begin() + index);
  auto fix = [&](int &i) {
    if (i > index || i >= count())
      i--;
  };
  fix(focused_);
  fix(anchor_);
  updateScrollBars();
  update();
}

void ListView::deleteAll() {
  items_.clear();
  focused_ = anchor_ = -1;
  band_ = false;
  scroll_ = {};
  updateScrollBars();
  update();
}

const std::string &ListView::itemText(int index, int column) const {
  static const std::string none;
  const auto &t = items_[index].texts;
  return column < (int)t.size() ? t[column] : none;
}

void ListView::setSelected(int index, bool on) {
  if (index < 0 || index >= count())
    return;
  if (on && (style() & LVS_SINGLESEL))
    for (Item &i : items_)
      i.selected = false;
  items_[index].selected = on;
  update();
}

void ListView::clearSelection() {
  for (Item &i : items_)
    i.selected = false;
  update();
}

void ListView::setFocusedItem(int index) {
  focused_ = anchor_ = index;
  update();
}

int ListView::firstSelected() const {
  for (int i = 0; i < count(); i++)
    if (items_[i].selected)
      return i;
  return -1;
}

std::vector<int> ListView::selection() const {
  std::vector<int> out;
  for (int i = 0; i < count(); i++)
    if (items_[i].selected)
      out.push_back(i);
  return out;
}

int ListView::headerHeight() const {
  if (view() != LVS_REPORT || (style() & LVS_NOCOLUMNHEADER))
    return 0;
  return font().height() + 4;
}

Size ListView::viewSize() const {
  const Rect c = clientRect();
  return {c.width(), std::max(0, c.height() - headerHeight())};
}

Size ListView::cell() const {
  const int icon_h = images() ? images()->height() : 0;
  switch (view()) {
  case LVS_ICON: return {ICON_SPACING, ICON_SPACING};
  case LVS_REPORT: {
    int w = 0;
    for (const Column &c : columns_)
      w += c.width;
    return {w, std::max(font().height(), icon_h) + 1};
  }
  default: {
    int w = 0;
    for (int i = 0; i < count(); i++)
      w = std::max(w, font().textWidth(itemText(i)));
    return {w + (images() ? images()->width() : 0) + 12, std::max(font().height(), icon_h) + 1};
  }
  }
}

int ListView::perLine() const {
  const Size v = viewSize(), c = cell();
  if (view() == LVS_ICON)
    return std::max(1, v.w / c.w);
  return std::max(1, v.h / std::max(1, c.h));
}

Rect ListView::cellRect(int index) const {
  const Size c = cell();
  switch (view()) {
  case LVS_ICON: {
    const int n = perLine();
    return Rect::xywh(index % n * c.w, index / n * c.h, c.w, c.h);
  }
  case LVS_REPORT: return Rect::xywh(0, REPORT_TOP + index * c.h, c.w, c.h);
  default: {
    const int n = perLine();
    return Rect::xywh(index / n * c.w, index % n * c.h, c.w, c.h);
  }
  }
}

Size ListView::contentSize() const {
  if (items_.empty() && view() != LVS_REPORT)
    return {};
  const Size c = cell();
  const int n = perLine(), lines = (count() + n - 1) / n;
  switch (view()) {
  case LVS_ICON: return {n * c.w, lines * c.h};
  case LVS_REPORT: return {c.w, count() * c.h};
  default: return {lines * c.w, std::min(n, count()) * c.h};
  }
}

std::vector<std::string> ListView::iconLabel(int index) const {
  // word wrap in the cell; at most two lines with an ellipsis, all of them with the focus
  const int width = ICON_SPACING - 4;
  std::vector<std::string> words, lines;
  std::string word;
  for (char ch : itemText(index) + " ") {
    if (ch != ' ')
      word += ch;
    else if (!word.empty())
      words.push_back(word), word.clear();
  }
  for (const std::string &w : words) {
    if (!lines.empty() && font().textWidth(lines.back() + " " + w) <= width)
      lines.back() += " " + w;
    else
      lines.push_back(w);
  }
  const bool full = index == focused_ && hasFocus();
  if (!full && lines.size() > 2) {
    for (size_t i = 2; i < lines.size(); i++)
      lines[1] += " " + lines[i];
    lines.resize(2);
  }
  for (std::string &l : lines) {
    if (font().textWidth(l) <= width)
      continue;
    while (!l.empty() && font().textWidth(l + "...") > width) {
      // whole UTF-8 characters
      do
        l.pop_back();
      while (!l.empty() && (l.back() & 0xC0) == 0x80);
    }
    l += "...";
  }
  return lines;
}

Rect ListView::iconRect(int index) const {
  const Rect r = cellRect(index);
  const ImageList *il = images();
  if (!il)
    return Rect::xywh(r.left, r.top, 0, 0);
  if (view() == LVS_ICON)
    return Rect::xywh(r.left + (r.width() - il->width()) / 2, r.top + ICON_TOP, il->width(), il->height());
  return Rect::xywh(r.left + (view() == LVS_REPORT ? REPORT_ICON_X : 0), r.top, il->width(), il->height());
}

Rect ListView::itemRect(int index) const {
  return cellRect(index).offset(-scroll_.x, headerHeight() - scroll_.y);
}

Rect ListView::labelRect(int index) const {
  const Point off(-scroll_.x, headerHeight() - scroll_.y);
  const Rect r = cellRect(index);
  if (view() == LVS_ICON) {
    const auto lines = iconLabel(index);
    int w = 0;
    for (const std::string &l : lines)
      w = std::max(w, font().textWidth(l));
    const int icon_h = images() ? images()->height() : 0;
    return Rect::xywh(r.left + (r.width() - w) / 2 - LABEL_PADDING, r.top + ICON_TOP + icon_h + LABEL_GAP, w + 2 * LABEL_PADDING,
                      font().height() * std::max<int>(1, lines.size()) + 2)
        .offset(off);
  }
  const Rect icon = iconRect(index);
  const int x = images() ? icon.right : r.left;
  const int state = states_ ? states_->width() : 0;
  int w = font().textWidth(itemText(index)) + (view() == LVS_REPORT ? 8 : 4);
  if (view() == LVS_REPORT && !columns_.empty())
    w = std::min(w, columns_[0].width - (x + state));
  return Rect(x + state, r.top, x + state + w, r.bottom).offset(off);
}

void ListView::updateScrollBars() {
  if (in_layout_)
    return;
  in_layout_ = true;
  // the bars change the view and with it the layout: a second round settles it
  for (int round = 0; round < 2; round++) {
    const Size v = viewSize(), content = contentSize();
    ScrollInfo h, vert;
    h.max = content.w - 1, h.page = std::max(1, v.w), h.pos = scroll_.x;
    vert.max = content.h - 1, vert.page = std::max(1, v.h), vert.pos = scroll_.y;
    if (view() == LVS_REPORT) {
      // whole rows
      const int rh = std::max(1, cell().h);
      vert.max = count() - 1, vert.page = std::max(1, v.h / rh), vert.pos = scroll_.y / rh;
    }
    if (view() == LVS_ICON)
      h.max = -1;
    if (view() == LVS_LIST || view() == LVS_SMALLICON)
      vert.max = -1;
    setScrollInfo(SB_HORZ, h);
    setScrollInfo(SB_VERT, vert);
  }
  in_layout_ = false;
  scrollTo(scroll_);
}

void ListView::scrollTo(Point p) {
  const Size v = viewSize(), content = contentSize();
  p.x = std::clamp(p.x, 0, std::max(0, content.w - v.w));
  if (view() == LVS_REPORT) {
    const int rh = std::max(1, cell().h), page = std::max(1, v.h / rh);
    p.y = std::clamp((p.y + rh / 2) / rh, 0, std::max(0, count() - page)) * rh;
  } else {
    p.y = std::clamp(p.y, 0, std::max(0, content.h - v.h));
  }
  if (view() == LVS_LIST) {
    const int w = std::max(1, cell().w);
    p.x = std::min((p.x + w - 1) / w * w, std::max(0, content.w - w));
    p.y = 0;
  }
  if (p != scroll_) {
    scroll_ = p;
    update();
  }
  if (scrollBarShown(SB_HORZ))
    setScrollPos(SB_HORZ, scroll_.x);
  if (scrollBarShown(SB_VERT))
    setScrollPos(SB_VERT, view() == LVS_REPORT ? scroll_.y / std::max(1, cell().h) : scroll_.y);
}

Size ListView::lineStep() const {
  const Size c = cell();
  switch (view()) {
  case LVS_ICON: return {c.w / 2, c.h / 2};
  case LVS_REPORT: return {10, c.h};
  default: return {c.w, c.h};
  }
}

void ListView::scrolled(int bar, int code, int pos) {
  const Size step = lineStep(), v = viewSize();
  const bool horz = bar == SB_HORZ;
  const int line = horz ? step.w : step.h, page = std::max(line, (horz ? v.w : v.h) - line);
  int now = horz ? scroll_.x : scroll_.y;
  const Size content = contentSize();
  switch (code) {
  case SB_LINEUP: now -= line; break;
  case SB_LINEDOWN: now += line; break;
  case SB_PAGEUP: now -= page; break;
  case SB_PAGEDOWN: now += page; break;
  case SB_THUMBTRACK:
  case SB_THUMBPOSITION: now = !horz && view() == LVS_REPORT ? pos * cell().h : pos; break;
  case SB_TOP: now = 0; break;
  case SB_BOTTOM: now = horz ? content.w : content.h; break;
  default: return;
  }
  scrollTo(horz ? Point(now, scroll_.y) : Point(scroll_.x, now));
}

void ListView::ensureVisible(int index) {
  if (index < 0 || index >= count())
    return;
  const Rect r = cellRect(index);
  const Size v = viewSize();
  Point p = scroll_;
  if (view() != LVS_REPORT) {
    if (r.right > p.x + v.w)
      p.x = r.right - v.w;
    if (r.left < p.x)
      p.x = r.left;
  }
  if (r.bottom > p.y + v.h)
    p.y = view() == LVS_REPORT ? r.bottom - v.h / r.height() * r.height() : r.bottom - v.h;
  if (r.top < p.y)
    p.y = r.top;
  scrollTo(p);
}

void ListView::resized() {
  updateScrollBars();
  Control::resized();
}

int ListView::hitTest(Point p) const {
  if (p.y < headerHeight())
    return -1;
  const Point off(-scroll_.x, headerHeight() - scroll_.y);
  for (int i = 0; i < count(); i++) {
    if (labelRect(i).contains(p) || iconRect(i).offset(off).contains(p))
      return i;
  }
  return -1;
}

void ListView::drawHeader(Canvas &c, const Rect &client) {
  const int h = headerHeight();
  if (!h)
    return;
  int x = -scroll_.x;
  for (int i = 0; i <= columnCount(); i++) {
    // the rest of the header is an empty raised item
    const bool rest = i == columnCount();
    const Rect r(x, 0, rest ? std::max(x, client.width()) : x + columns_[i].width, h);
    if (rest && r.width() <= 0)
      break;
    x = r.right;
    if (themed()) {
      // the last item reaches under the view's edge
      const bool pushed = !rest && header_pressed_ && i == pressed_column_;
      themeStone(c, rest ? Rect(r.left, r.top, r.right + 2, r.bottom) : r, pushed);
      if (rest)
        break;
      const Rect text = Rect(r.left + SUBITEM_PADDING, r.top, r.right - SUBITEM_PADDING, r.bottom).offset(pushed, pushed);
      themeText(c, font(), columns_[i].text, text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
      continue;
    }
    c.fill(r, sysColor(COLOR_BTNFACE));
    if (rest) {
      c.edge(Rect(r.left, r.top, r.right + 2, r.bottom), EDGE_RAISED, BF_TOP | BF_BOTTOM | BF_LEFT | BF_SOFT);
      break;
    }
    const bool down = header_pressed_ && i == pressed_column_;
    if (down)
      c.frame(r, sysColor(COLOR_BTNSHADOW));
    else
      c.edge(r, EDGE_RAISED, BF_RECT | BF_SOFT);
    const Rect text = Rect(r.left + SUBITEM_PADDING, r.top, r.right - SUBITEM_PADDING, r.bottom).offset(down ? 1 : 0, down ? 1 : 0);
    c.drawText(font(), columns_[i].text, text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS,
               sysColor(COLOR_BTNTEXT));
  }
}

void ListView::paintClient(Canvas &c, const Rect &client) {
  const bool enabled = isEnabled(), focus = hasFocus();
  if (themed() && !enabled)
    themeMarble(c, client);
  else
    erase(c, client, sysColor(enabled ? COLOR_WINDOW : COLOR_BTNFACE));
  const int top = headerHeight();
  const auto outer = c.save();
  c.clip(Rect(0, top, client.width(), client.height()));
  const Point off(-scroll_.x, top - scroll_.y);
  const ImageList *il = images();
  for (int i = 0; i < count(); i++) {
    const Rect r = itemRect(i);
    if (r.bottom <= top || r.top >= client.bottom || r.right <= 0 || r.left >= client.right)
      continue;
    const Item &item = items_[i];
    const bool selected = item.selected && (focus || (style() & LVS_SHOWSELALWAYS));
    const Rect icon = iconRect(i).offset(off), label = labelRect(i);
    if (il && item.image >= 0 && item.image < il->count()) {
      if (selected && focus && view() != LVS_REPORT)
        il->drawBlended(c, item.image, icon.left, icon.top, sysColor(COLOR_HIGHLIGHT));
      else
        il->draw(c, item.image, icon.left, icon.top);
    }
    if (states_ && item.state > 0 && item.state < states_->count())
      states_->draw(c, item.state, label.left - states_->width(), r.top + (r.height() - states_->height()) / 2);
    Color fg = sysColor(enabled ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT);
    if (selected) {
      c.fill(label, sysColor(focus ? COLOR_HIGHLIGHT : COLOR_BTNFACE));
      if (focus)
        fg = sysColor(COLOR_HIGHLIGHTTEXT);
    }
    if (view() == LVS_ICON) {
      int y = label.top;
      for (const std::string &l : iconLabel(i)) {
        c.text(font(), label.left + (label.width() - font().textWidth(l)) / 2, y, l, fg);
        y += font().height();
      }
    } else {
      c.drawText(font(), item.texts.empty() ? std::string() : item.texts[0], Rect(label.left + 2, label.top, label.right, label.bottom),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | (view() == LVS_REPORT ? (unsigned)DT_END_ELLIPSIS : 0u), fg);
    }
    if (focus && i == focused_)
      c.focusRect(label);
    if (view() == LVS_REPORT) {
      int x = r.left + (columns_.empty() ? 0 : columns_[0].width);
      for (int col = 1; col < columnCount(); col++) {
        const int w = columns_[col].width;
        c.drawText(font(), itemText(i, col), Rect(x + SUBITEM_PADDING, r.top, x + w - SUBITEM_PADDING, r.bottom),
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS,
                   sysColor(enabled ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
        x += w;
      }
    }
  }
  if (band_)
    c.focusRect(bandRect().offset(off));
  c.restore(outer);
  drawHeader(c, client);
}

void ListView::selectionChanged() {
  update();
  if (onSelChanged)
    onSelChanged();
}

void ListView::clickSelect(int index, unsigned mods) {
  const bool multi = !(style() & LVS_SINGLESEL);
  if (multi && (mods & MOD_SHIFT) && anchor_ >= 0) {
    for (int i = 0; i < count(); i++)
      items_[i].selected = i >= std::min(anchor_, index) && i <= std::max(anchor_, index);
  } else if (multi && (mods & MOD_CONTROL)) {
    items_[index].selected = !items_[index].selected;
    anchor_ = index;
  } else {
    for (Item &i : items_)
      i.selected = false;
    items_[index].selected = true;
    anchor_ = index;
  }
  focused_ = index;
  ensureVisible(index);
  selectionChanged();
}

void ListView::moveFocus(int index, unsigned mods) {
  if (count() == 0)
    return;
  index = std::clamp(index, 0, count() - 1);
  if ((mods & MOD_CONTROL) && !(style() & LVS_SINGLESEL)) {
    // only the focus moves
    focused_ = index;
    ensureVisible(index);
    update();
    return;
  }
  clickSelect(index, mods & MOD_SHIFT);
}

Rect ListView::bandRect() const {
  return Rect(std::min(band_from_.x, band_to_.x), std::min(band_from_.y, band_to_.y), std::max(band_from_.x, band_to_.x) + 1,
              std::max(band_from_.y, band_to_.y) + 1);
}

int ListView::dividerAt(Point p) const {
  if (p.y < 0 || p.y >= headerHeight())
    return -1;
  int x = -scroll_.x, found = -1;
  for (int i = 0; i < columnCount(); i++) {
    x += columns_[i].width;
    if (std::abs(p.x - x) <= DIVIDER_GRAB)
      found = i;
  }
  return found;
}

int ListView::columnAt(Point p) const {
  if (p.y < 0 || p.y >= headerHeight())
    return -1;
  int x = -scroll_.x;
  for (int i = 0; i < columnCount(); i++) {
    if (p.x >= x && p.x < x + columns_[i].width)
      return i;
    x += columns_[i].width;
  }
  return -1;
}

void ListView::mouseDown(const MouseEvent &e) {
  const int b = borderWidth();
  const Point p(e.pos.x - b, e.pos.y - b);
  if (e.button == MouseButton::Left && p.y < headerHeight()) {
    if (const int d = dividerAt(p); d >= 0) {
      sizing_column_ = d;
      sizing_offset_ = p.x - columns_[d].width;
    } else if (!(style() & LVS_NOSORTHEADER)) {
      pressed_column_ = columnAt(p);
      header_pressed_ = pressed_column_ >= 0;
    }
    update();
    return;
  }
  setFocus();
  const int i = hitTest(p);
  if (i >= 0) {
    // a right click on a selected item keeps the selection
    if (e.button == MouseButton::Left || !items_[i].selected)
      clickSelect(i, e.button == MouseButton::Left ? e.mods : 0);
    return;
  }
  const bool had = firstSelected() >= 0;
  if (!(e.mods & (MOD_CONTROL | MOD_SHIFT)))
    clearSelection();
  if (had)
    selectionChanged();
  if (e.button == MouseButton::Left && !(style() & LVS_SINGLESEL)) {
    band_ = true;
    band_from_ = band_to_ = Point(p.x + scroll_.x, p.y - headerHeight() + scroll_.y);
    band_base_.clear();
    for (const Item &item : items_)
      band_base_.push_back(item.selected);
  }
}

void ListView::mouseDoubleClick(const MouseEvent &e) {
  const int b = borderWidth();
  const Point p(e.pos.x - b, e.pos.y - b);
  if (p.y < headerHeight()) {
    if (const int d = dividerAt(p); d >= 0 && e.button == MouseButton::Left)
      autoSizeColumn(d);
    else
      mouseDown(e);
    return;
  }
  mouseDown(e);
  band_ = false;
  if (e.button == MouseButton::Left && onDoubleClick)
    onDoubleClick(hitTest(p));
}

void ListView::mouseMove(const MouseEvent &e) {
  const int b = borderWidth();
  const Point p(e.pos.x - b, e.pos.y - b);
  header_cursor_ = sizing_column_ >= 0 || dividerAt(p) >= 0;
  if (sizing_column_ >= 0) {
    setColumnWidth(sizing_column_, p.x - sizing_offset_);
    return;
  }
  if (pressed_column_ >= 0) {
    header_pressed_ = columnAt(p) == pressed_column_;
    update();
    return;
  }
  if (!band_)
    return;
  const Size v = viewSize();
  if (p.y < headerHeight())
    scrollTo({scroll_.x, scroll_.y - lineStep().h});
  else if (p.y >= headerHeight() + v.h)
    scrollTo({scroll_.x, scroll_.y + lineStep().h});
  band_to_ = Point(p.x + scroll_.x, p.y - headerHeight() + scroll_.y);
  const Rect area = bandRect();
  const Point off(scroll_.x, scroll_.y - headerHeight());
  bool changed = false;
  for (int i = 0; i < count() && i < (int)band_base_.size(); i++) {
    const bool in = !labelRect(i).offset(off).intersected(area).empty() || !iconRect(i).intersected(area).empty();
    const bool sel = in != band_base_[i];
    changed |= sel != items_[i].selected;
    items_[i].selected = sel;
  }
  if (changed)
    selectionChanged();
  update();
}

void ListView::mouseUp(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  const int column = header_pressed_ ? pressed_column_ : -1;
  captureLost();
  if (column >= 0 && onColumnClick)
    onColumnClick(column);
}

void ListView::captureLost() {
  pressed_column_ = sizing_column_ = -1;
  header_pressed_ = band_ = false;
  update();
}

void ListView::mouseWheel(Point, int delta) {
  wheel_rest_ += delta;
  const int notches = wheel_rest_ / 120;
  if (!notches)
    return;
  wheel_rest_ -= notches * 120;
  if (view() == LVS_LIST)
    scrollTo({scroll_.x - notches * lineStep().w, 0});
  else
    scrollTo({scroll_.x, scroll_.y - notches * lineStep().h * (view() == LVS_REPORT ? 3 : 1)});
}

bool ListView::keyDown(const KeyEvent &e) {
  const int n = perLine();
  const int now = focused_;
  int to = now;
  switch (e.key) {
  case VK_SPACE:
    if (now >= 0)
      clickSelect(now, e.mods & (MOD_CONTROL | MOD_SHIFT));
    return true;
  case VK_HOME: to = 0; break;
  case VK_END: to = count() - 1; break;
  case VK_UP: to = now < 0 ? 0 : view() == LVS_ICON ? now - n : now - 1; break;
  case VK_DOWN: to = now < 0 ? 0 : view() == LVS_ICON ? now + n : now + 1; break;
  case VK_LEFT:
    if (view() == LVS_REPORT) {
      scrolled(SB_HORZ, SB_LINEUP, 0);
      return true;
    }
    to = now < 0 ? 0 : view() == LVS_ICON ? now - 1 : now - n;
    break;
  case VK_RIGHT:
    if (view() == LVS_REPORT) {
      scrolled(SB_HORZ, SB_LINEDOWN, 0);
      return true;
    }
    to = now < 0 ? 0 : view() == LVS_ICON ? now + 1 : now + n;
    break;
  case VK_PRIOR:
  case VK_NEXT: {
    const int lines = std::max(1, viewSize().h / std::max(1, cell().h));
    const int page = view() == LVS_ICON ? lines * n : view() == LVS_REPORT ? lines : n;
    to = std::clamp(now + (e.key == VK_NEXT ? page : -page), 0, std::max(0, count() - 1));
    break;
  }
  default: return false;
  }
  if (count() == 0 || to < 0 || to >= count())
    return true;
  if (to != now || !items_[to].selected)
    moveFocus(to, e.mods);
  return true;
}

bool ListView::charInput(uint32_t ch) {
  if (ch <= 0x20 || ch >= 0x80 || count() == 0)
    return ch == ' ';
  // typing searches the item; the same letter again goes to the next one
  const double now = App::time();
  if (now - search_time_ > 1.0)
    search_.clear();
  search_time_ = now;
  const std::string typed = lowerCase(std::string(1, (char)ch));
  if (search_ != typed)
    search_ += typed;
  const int start = search_.size() > 1 ? std::max(0, focused_) : focused_ + 1;
  for (int k = 0; k < count(); k++) {
    const int i = (start + k) % count();
    if (lowerCase(itemText(i)).compare(0, search_.size(), search_) == 0) {
      clickSelect(i, 0);
      break;
    }
  }
  return true;
}

} // namespace ui
