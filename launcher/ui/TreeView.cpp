#include "TreeView.h"
#include "Edit.h"
#include "ScrollBar.h"
#include "Window.h"

#include <algorithm>
#include <ctype.h>
#include <string.h>

namespace ui {

namespace {

constexpr int DRAG_DISTANCE = 4;   // SM_CXDRAG / SM_CYDRAG
constexpr double SEARCH_DELAY = 1; // type-ahead: seconds between keys of one search
constexpr int WHEEL_LINES = 3;     // SPI_GETWHEELSCROLLLINES

bool searchChar(uint32_t c) {
  if (c < 0x20 || c == 0x7F)
    return false;
  if (c >= 0x80)
    return true;
  return isalnum((int)c) || strchr(".`!@#$%^&*()-_+=\\]}[{/?><,~", (int)c);
}

uint32_t lowerChar(uint32_t c) {
  if (c < 0x80)
    return (uint32_t)tolower((int)c);
  if ((c >= 0xC0 && c <= 0xDE && c != 0xD7))
    return c + 0x20;
  return c;
}

} // namespace

// TreeItem ---------------------------------------------------------------------------------------

int TreeItem::index() const {
  if (!siblings_)
    return -1;
  for (size_t i = 0; i < siblings_->size(); i++)
    if ((*siblings_)[i].get() == this)
      return (int)i;
  return -1;
}

TreeItem *TreeItem::nextSibling() const {
  const int i = index();
  return i >= 0 && i + 1 < (int)siblings_->size() ? (*siblings_)[i + 1].get() : nullptr;
}

TreeItem *TreeItem::prevSibling() const {
  const int i = index();
  return i > 0 ? (*siblings_)[i - 1].get() : nullptr;
}

// TreeView ---------------------------------------------------------------------------------------

TreeView::TreeView(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {
  setFocusable(true);
}

TreeView::~TreeView() {
  stopEditTimer();
  // TVN_DELETEITEM is not sent while the control goes away with its owner
  onDeleteItem = nullptr;
}

void TreeView::setStyle(uint32_t style) {
  Control::setStyle(style);
  for (TreeItem *i : shownItems())
    i->text_width_ = -1;
  relayout();
}

bool TreeView::lar() const {
  // lines at the root need lines or buttons as well
  return (style() & (TVS_LINESATROOT | TVS_HASLINES | TVS_HASBUTTONS)) > TVS_LINESATROOT;
}

Point TreeView::toClient(Point p) const {
  const Rect c = clientRect();
  return {p.x - c.left, p.y - c.top};
}

// items ------------------------------------------------------------------------------------------

TreeItem *TreeView::insertItem(TreeItem *parent, int index, const std::string &text, int image, int selected_image,
                               uintptr_t data) {
  auto &list = parent ? parent->children_ : roots_;
  auto item = std::make_unique<TreeItem>();
  item->parent_ = parent;
  item->siblings_ = &list;
  item->text_ = text;
  item->image_ = image;
  item->selected_image_ = selected_image;
  item->data_ = data;
  TreeItem *raw = item.get();
  if (index < 0 || index > (int)list.size())
    index = (int)list.size();
  list.insert(list.begin() + index, std::move(item));
  relayout();
  return raw;
}

bool TreeView::isDescendant(const TreeItem *ancestor, const TreeItem *item) const {
  for (const TreeItem *i = item; i; i = i->parent_)
    if (i == ancestor)
      return true;
  return false;
}

void TreeView::notifyDelete(TreeItem *item) {
  for (auto &c : item->children_)
    notifyDelete(c.get());
  if (onDeleteItem)
    onDeleteItem(item);
}

void TreeView::removeItem(TreeItem *item) {
  // the selection moves to the next sibling, the previous one or the parent
  if (edit_item_ && isDescendant(item, edit_item_))
    endEditLabel(true);
  if (selected_ && isDescendant(item, selected_)) {
    const auto &sibs = childrenOf(item->parent_);
    TreeItem *next = nullptr;
    for (size_t i = 0; i < sibs.size(); i++)
      if (sibs[i].get() == item) {
        if (i + 1 < sibs.size())
          next = sibs[i + 1].get();
        else if (i > 0)
          next = sibs[i - 1].get();
      }
    if (!next)
      next = item->parent_;
    selected_->selected_ = false;
    TreeItem *old = selected_;
    selected_ = nullptr;
    focused_ = nullptr;
    if (next) {
      next->selected_ = true;
      selected_ = focused_ = next;
    }
    if (onSelChanged)
      onSelChanged(old == item || isDescendant(item, old) ? nullptr : old, selected_, TVC_UNKNOWN);
  }
  if (focused_ && isDescendant(item, focused_))
    focused_ = selected_;
  if (drop_ && isDescendant(item, drop_))
    drop_ = nullptr;
  if (press_hit_.item && isDescendant(item, press_hit_.item))
    press_hit_ = Hit(), press_ = PressNone;
  notifyDelete(item);
  auto &list = item->parent_ ? item->parent_->children_ : roots_;
  for (auto it = list.begin(); it != list.end(); ++it)
    if (it->get() == item) {
      list.erase(it);
      break;
    }
}

void TreeView::deleteItem(TreeItem *item) {
  if (!item)
    return;
  TreeItem *parent = item->parent_;
  removeItem(item);
  // a parent without children has nothing to expand
  if (parent && parent->children_.empty())
    parent->expanded_ = false;
  relayout();
}

void TreeView::deleteChildren(TreeItem *item) {
  auto &list = item ? item->children_ : roots_;
  while (!list.empty())
    removeItem(list.back().get());
  relayout();
}

void TreeView::deleteAll() {
  endEditLabel(true);
  deleteChildren(nullptr);
  top_ = 0;
  scroll_x_ = 0;
  relayout();
}

void TreeView::setItemText(TreeItem *item, const std::string &text) {
  item->text_ = text;
  item->text_width_ = -1;
  relayout();
}

void TreeView::setItemImage(TreeItem *item, int image, int selected_image) {
  item->image_ = image;
  item->selected_image_ = selected_image;
  update();
}

void TreeView::setStateImage(TreeItem *item, int index) {
  item->state_image_ = index;
  relayout();
}

void TreeView::setBold(TreeItem *item, bool bold) {
  item->bold_ = bold;
  item->text_width_ = -1;
  relayout();
}

void TreeView::setImageList(const ImageList *list) {
  images_ = list;
  relayout();
}

void TreeView::setStateImageList(const ImageList *list) {
  state_images_ = list;
  relayout();
}

void TreeView::setBoldFont(std::shared_ptr<Font> font) {
  bold_font_ = std::move(font);
  for (TreeItem *i : shownItems())
    i->text_width_ = -1;
  relayout();
}

void TreeView::setIndent(int indent) {
  indent_ = std::max(indent, 0);
  relayout();
}

int TreeView::itemHeight() const {
  if (custom_height_ > 0)
    return custom_height_;
  // the text plus the focus rectangle and a margin, at least the images; even unless
  // TVS_NONEVENHEIGHT
  const Font &f = font();
  int h = std::max(16, f.height() + f.metrics().external_leading + 3);
  if (images_)
    h = std::max(h, images_->height());
  if (!(style() & TVS_NONEVENHEIGHT))
    h &= ~1;
  return h;
}

void TreeView::setItemHeight(int height) {
  custom_height_ = height;
  relayout();
}

const Font &TreeView::itemFont(const TreeItem *item) const {
  if (item->bold_ && bold_font_)
    return *bold_font_;
  return font();
}

std::shared_ptr<Font> TreeView::itemFontPtr(const TreeItem *item) const {
  if (item->bold_ && bold_font_)
    return bold_font_;
  return fontPtr();
}

int TreeView::textWidth(const TreeItem *item) const {
  if (item->text_width_ < 0)
    item->text_width_ = itemFont(item).textWidth(item->text_);
  return item->text_width_;
}

TreeView::Metrics TreeView::metrics(const TreeItem *item) const {
  Metrics m;
  m.lines = indent_ * (lar() ? item->level_ : item->level_ - 1) - scroll_x_;
  m.state = m.lines + indent_;
  m.image = m.state + (item->state_image_ && state_images_ ? state_images_->width() : 0);
  m.label = m.image + (images_ ? images_->width() + 3 : 0);
  m.text_width = textWidth(item);
  return m;
}

// the shown list -------------------------------------------------------------------------------

void TreeView::rebuildList() const {
  list_.clear();
  std::function<void(const std::vector<std::unique_ptr<TreeItem>> &, int, bool)> walk =
      [&](const std::vector<std::unique_ptr<TreeItem>> &items, int level, bool shown) {
        for (const auto &i : items) {
          i->level_ = level;
          i->order_ = shown ? (int)list_.size() : -1;
          if (shown)
            list_.push_back(i.get());
          walk(i->children_, level + 1, shown && i->expanded_);
        }
      };
  walk(roots_, 0, true);
  list_dirty_ = false;
}

const std::vector<TreeItem *> &TreeView::shownItems() const {
  if (list_dirty_)
    rebuildList();
  return list_;
}

int TreeView::visibleCount() const {
  const int h = itemHeight();
  return h > 0 ? clientRect().height() / h : 0;
}

int TreeView::maxTop() const { return std::max(0, (int)shownItems().size() - visibleCount()); }

TreeItem *TreeView::firstVisible() const {
  const auto &l = shownItems();
  return top_ < (int)l.size() ? l[top_] : nullptr;
}

void TreeView::setFirstVisible(TreeItem *item) {
  shownItems();
  if (item && item->order_ >= 0)
    scrollTo(item->order_);
}

int TreeView::rowTop(const TreeItem *item) const { return (item->order_ - top_) * itemHeight(); }

void TreeView::relayout() {
  list_dirty_ = true;
  shownItems();
  updateScrollBars();
  update();
}

void TreeView::updateScrollBars() {
  if (in_layout_)
    return;
  in_layout_ = true;
  const auto &l = shownItems();
  const int h = itemHeight();
  int tree_w = 0;
  for (const TreeItem *i : l)
    tree_w = std::max(tree_w, metrics(i).label + textWidth(i) + 4);
  tree_w += scroll_x_;
  const int tree_h = (int)l.size() * h;

  // the area without scroll bars; adding one bar may need the other
  const int bw = borderWidth();
  const int W = std::max(0, width() - 2 * bw), H = std::max(0, height() - 2 * bw);
  const int sb = scrollBarSize();
  bool vert = false, horz = false;
  if (!(style() & TVS_NOSCROLL)) {
    if (tree_h > H) {
      vert = true;
      horz = tree_w > W - sb;
    } else {
      horz = tree_w > W || scroll_x_ > 0;
    }
    if (!vert && horz && tree_h > H - sb)
      vert = true;
  }

  ScrollInfo v;
  if (vert) {
    const int count = std::max(1, (H - (horz ? sb : 0)) / std::max(1, h));
    v.min = 0;
    v.max = (int)l.size() - 1;
    v.page = count;
  }
  top_ = std::clamp(top_, 0, std::max(0, (int)l.size() - std::max(1, (H - (horz ? sb : 0)) / std::max(1, h))));
  if (!vert)
    top_ = 0;
  v.pos = top_;
  setScrollInfo(SB_VERT, v);

  ScrollInfo hs;
  if (horz) {
    hs.min = 0;
    hs.max = tree_w - 1;
    hs.page = std::max(1, W - (vert ? sb : 0));
    scroll_x_ = std::clamp(scroll_x_, 0, std::max(0, hs.max - hs.page + 1));
  } else {
    scroll_x_ = 0;
  }
  hs.pos = scroll_x_;
  setScrollInfo(SB_HORZ, hs);
  in_layout_ = false;
}

void TreeView::resized() {
  if (edit_)
    endEditLabel(false);
  relayout();
}

void TreeView::scrollTo(int top) {
  top = std::clamp(top, 0, maxTop());
  if (top == top_)
    return;
  top_ = top;
  setScrollPos(SB_VERT, top_);
  update();
}

void TreeView::scrollXTo(int x) {
  const ScrollInfo i = scrollInfo(SB_HORZ);
  x = std::clamp(x, 0, std::max(0, i.max - i.page + 1));
  if (!scrollBarShown(SB_HORZ))
    x = 0;
  if (x == scroll_x_)
    return;
  scroll_x_ = x;
  setScrollPos(SB_HORZ, x);
  update();
}

void TreeView::scrolled(int bar, int code, int pos) {
  if (edit_)
    endEditLabel(false);
  if (bar == SB_VERT) {
    const int page = std::max(1, visibleCount());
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
  } else {
    const int h = itemHeight(), w = clientRect().width();
    switch (code) {
    case SB_LINELEFT: scrollXTo(scroll_x_ - h); break;
    case SB_LINERIGHT: scrollXTo(scroll_x_ + h); break;
    case SB_PAGELEFT: scrollXTo(scroll_x_ - w); break;
    case SB_PAGERIGHT: scrollXTo(scroll_x_ + w); break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: scrollXTo(pos); break;
    case SB_LEFT: scrollXTo(0); break;
    case SB_RIGHT: scrollXTo(1 << 20); break;
    default: break;
    }
  }
}

// selection, expanding ---------------------------------------------------------------------------

bool TreeView::select(TreeItem *item, int cause) {
  if (item == selected_) {
    if (item)
      ensureVisible(item);
    focused_ = item;
    update();
    return true;
  }
  if (onSelChanging && onSelChanging(selected_, item, cause))
    return false;
  TreeItem *old = selected_;
  if (old)
    old->selected_ = false;
  selected_ = focused_ = item;
  if (item) {
    item->selected_ = true;
    ensureVisible(item);
  }
  update();
  if (onSelChanged)
    onSelChanged(old, item, cause);
  return true;
}

void TreeView::setDropHilite(TreeItem *item) {
  if (item == drop_)
    return;
  drop_ = item;
  update();
}

void TreeView::ensureVisible(TreeItem *item) {
  if (!item)
    return;
  for (TreeItem *p = item->parent_; p; p = p->parent_)
    if (!p->expanded_)
      expandItem(p, false);
  shownItems();
  if (item->order_ < 0)
    return;
  const int count = visibleCount();
  if (item->order_ < top_)
    scrollTo(item->order_);
  else if (item->order_ >= top_ + count && item->order_ > top_)
    scrollTo(item->order_ - count + 1);
}

bool TreeView::expand(TreeItem *item, int action, bool user) {
  if (!item)
    return false;
  switch (action) {
  case TVE_EXPAND: return expandItem(item, user);
  case TVE_COLLAPSE: return collapseItem(item, user);
  case TVE_TOGGLE: return item->expanded_ ? collapseItem(item, user) : expandItem(item, user);
  default: return false;
  }
}

bool TreeView::expandItem(TreeItem *item, bool user) {
  if (item->expanded_ || !hasChildren(item))
    return false;
  const bool notify = user || !item->expanded_once_;
  if (notify && onItemExpanding && onItemExpanding(item, true))
    return false;
  // the handler may have replaced the children
  if (!hasChildren(item))
    return false;
  item->expanded_ = true;
  item->expanded_once_ = true;
  if (notify && onItemExpanded)
    onItemExpanded(item, true);
  relayout();

  // scroll up so that as many of the children as possible show
  if (item->order_ >= 0 && !item->children_.empty()) {
    const TreeItem *last = item->children_.back().get();
    while (last->expanded_ && !last->children_.empty())
      last = last->children_.back().get();
    const int children = last->order_ - item->order_;
    const int pos = item->order_ - top_;
    const int below = visibleCount() - pos - 1;
    if (pos > 0 && children > below)
      scrollTo(top_ + std::min(children - below, pos));
  }
  return true;
}

bool TreeView::collapseItem(TreeItem *item, bool user) {
  if (!item->expanded_ || !hasChildren(item))
    return false;
  if (user && onItemExpanding && onItemExpanding(item, false))
    return false;
  item->expanded_ = false;
  if (user && onItemExpanded)
    onItemExpanded(item, false);
  if (edit_item_ && edit_item_ != item && isDescendant(item, edit_item_))
    endEditLabel(true);
  // a selection inside goes to the collapsed item
  if (selected_ && selected_ != item && isDescendant(item, selected_))
    select(item, TVC_UNKNOWN);
  if (focused_ && focused_ != item && isDescendant(item, focused_))
    focused_ = selected_;
  relayout();
  return true;
}

void TreeView::toggle(TreeItem *item, bool user) {
  if (item->expanded_)
    collapseItem(item, user);
  else
    expandItem(item, user);
}

TreeItem *TreeView::listItem(TreeItem *from, int delta) const {
  const auto &l = shownItems();
  if (l.empty())
    return nullptr;
  const int i = from && from->order_ >= 0 ? from->order_ : 0;
  return l[std::clamp(i + delta, 0, (int)l.size() - 1)];
}

// geometry ---------------------------------------------------------------------------------------

TreeView::Hit TreeView::hitTest(Point p) const {
  Hit h;
  const Point cp = toClient(p);
  const Rect client = clientRect();
  h.flags = 0;
  if (cp.x < 0)
    h.flags |= TVHT_TOLEFT;
  else if (cp.x >= client.width())
    h.flags |= TVHT_TORIGHT;
  if (cp.y < 0)
    h.flags |= TVHT_ABOVE;
  else if (cp.y >= client.height())
    h.flags |= TVHT_BELOW;
  if (h.flags)
    return h;
  const int ih = itemHeight();
  const auto &l = shownItems();
  const int row = top_ + cp.y / std::max(1, ih);
  if (row >= (int)l.size()) {
    h.flags = TVHT_NOWHERE;
    return h;
  }
  TreeItem *item = l[row];
  const Metrics m = metrics(item);
  h.item = item;
  if (cp.x < m.lines)
    h.flags = TVHT_ONITEMINDENT;
  else if (cp.x < m.state)
    h.flags = (style() & TVS_HASBUTTONS) && hasChildren(item) ? TVHT_ONITEMBUTTON : TVHT_ONITEMINDENT;
  else if (cp.x < m.image)
    h.flags = TVHT_ONITEMSTATEICON;
  else if (cp.x < m.label)
    h.flags = TVHT_ONITEMICON;
  else if (cp.x < m.label + m.text_width + 4)
    h.flags = TVHT_ONITEMLABEL;
  else
    h.flags = TVHT_ONITEMRIGHT;
  return h;
}

std::string TreeView::toolTip(Point local, Point *at) const {
  const Hit hit = hitTest(local);
  if ((style() & TVS_NOTOOLTIPS) || editing() || dragging() || !hit.item || !(hit.flags & TVHT_ONITEMLABEL))
    return {};
  const Rect r = itemRect(hit.item, true), client = clientRect();
  if (r.left >= client.left && r.right <= client.right)
    return {};
  *at = {r.left - 1, r.top - 1};
  return hit.item->text();
}

Rect TreeView::itemRect(const TreeItem *item, bool text_only) const {
  shownItems();
  if (!item || item->order_ < 0)
    return {};
  const Rect client = clientRect();
  const int top = rowTop(item), ih = itemHeight();
  Rect r = text_only ? Rect(metrics(item).label, top, metrics(item).label + textWidth(item) + 4, top + ih)
                     : Rect(0, top, client.width(), top + ih);
  return r.offset(client.left, client.top);
}

// painting ---------------------------------------------------------------------------------------

bool TreeView::highlighted(const TreeItem *item, bool in_focus) const {
  if (item == drop_)
    return true;
  if (drop_)
    return false;
  if (item == focused_ && !item->selected_)
    return true;
  return item->selected_ && (!focused_ || item == focused_) && (in_focus || (style() & TVS_SHOWSELALWAYS));
}

void TreeView::drawItem(Canvas &c, const TreeItem *item, int top, bool in_focus) const {
  const int ih = itemHeight(), bottom = top + ih;
  const Metrics m = metrics(item);
  const int cy = top + ih / 2;
  const Color line = sysColor(COLOR_GRAYTEXT), bk = sysColor(COLOR_WINDOW), fg = sysColor(COLOR_WINDOWTEXT);

  // lines and the expand button in the indent of the item
  if (lar() || item->level_ > 0) {
    const int cx = m.lines + indent_ / 2 - 1;
    if (style() & TVS_HASLINES) {
      // dotted like a PS_ALTERNATE pen: every other pixel from the center of the button to the
      // right and from the top of the row down (DeveloperViewExpandAndSelectNetworkOn.png)
      auto dots_h = [&](int x1, int x2, int y) {
        for (int x = x1; x < x2; x++)
          if (((x - cx) & 1) == 0)
            c.pixel(x, y, line);
      };
      auto dots_v = [&](int x, int y1, int y2) {
        for (int y = y1; y < y2; y++)
          if (((y - top) & 1) == 0)
            c.pixel(x, y, line);
      };
      dots_h(cx, m.state, cy);
      if (item->prevSibling() || item->parent_)
        dots_v(cx, top, cy);
      if (item->nextSibling())
        dots_v(cx, cy, bottom);
      // the lines of the ancestors that have more siblings below
      for (const TreeItem *p = item->parent_; p; p = p->parent_) {
        if (!p->nextSibling() || (!lar() && p->level_ == 0))
          continue;
        const int px = indent_ * (lar() ? p->level_ : p->level_ - 1) - scroll_x_ + indent_ / 2 - 1;
        dots_v(px, top, bottom);
      }
    }
    if ((style() & TVS_HASBUTTONS) && hasChildren(item)) {
      const Rect box(cx - 4, cy - 4, cx + 5, cy + 5);
      c.fill(box, bk);
      c.frame(box, line);
      c.hline(cx - 2, cx + 3, cy, fg);
      if (!item->expanded_)
        c.vline(cx, cy - 2, cy + 3, fg);
    }
  }

  // the state image at the bottom of the row, the image centered
  if (state_images_ && item->state_image_)
    state_images_->draw(c, item->state_image_, m.state, bottom - state_images_->height());
  if (images_) {
    const int index = item->selected_ ? item->selected_image_ : item->image_;
    images_->draw(c, index, m.image, top + (ih - images_->height()) / 2);
  }

  // the label (not while it is edited)
  if (item == edit_item_)
    return;
  const Rect label(m.label, top, m.label + m.text_width + 4, bottom);
  Color text = fg, back = bk;
  if (highlighted(item, in_focus)) {
    if (item == drop_ || in_focus)
      text = sysColor(COLOR_HIGHLIGHTTEXT), back = sysColor(COLOR_HIGHLIGHT);
    else
      text = sysColor(COLOR_BTNTEXT), back = sysColor(COLOR_BTNFACE);
  }
  c.fill(label, back);
  const Font &f = itemFont(item);
  const Canvas::State s = c.save();
  c.clip(label);
  c.text(f, label.left + 2, top + (ih - f.height()) / 2, item->text_, text);
  c.restore(s);
  if (in_focus && item == focused_ && !drop_)
    c.focusRect(label, text, back);
}

void TreeView::paintClient(Canvas &c, const Rect &client) {
  c.fill(client, sysColor(COLOR_WINDOW));
  const auto &l = shownItems();
  const int ih = itemHeight();
  const bool in_focus = hasFocus() || edit_;
  for (int i = top_, y = 0; i < (int)l.size() && y < client.height(); i++, y += ih)
    drawItem(c, l[i], y, in_focus);
}

Image TreeView::createDragImage(const TreeItem *item) const {
  // the icon and the label on the window color, like TVM_CREATEDRAGIMAGE
  const Font &f = itemFont(item);
  const int iw = images_ ? images_->width() : 0, ih = std::max(images_ ? images_->height() : 0, f.height());
  const int tw = textWidth(item);
  Image img(iw + (iw ? 3 : 0) + tw + 4, ih, sysColor(COLOR_WINDOW));
  Canvas c(img);
  if (images_)
    images_->draw(c, item->image_, 0, (ih - images_->height()) / 2);
  c.text(f, iw + (iw ? 3 : 0) + 2, (ih - f.height()) / 2, item->text_, sysColor(COLOR_WINDOWTEXT));
  return img;
}

void TreeView::setDragImage(const Image &image, Point hotspot) {
  drag_image_ = image;
  drag_hotspot_ = hotspot;
  update();
}

void TreeView::paintOverlay(Canvas &c) {
  if (drag_ == DragNone || drag_image_.empty())
    return;
  // ImageList_DragMove: the image half dithered over the window
  const int x0 = drag_pos_.x - drag_hotspot_.x, y0 = drag_pos_.y - drag_hotspot_.y;
  for (int y = 0; y < drag_image_.height(); y++)
    for (int x = 0; x < drag_image_.width(); x++)
      if (((x0 + x + y0 + y) & 1) == 0 && alpha(drag_image_.pixel(x, y)))
        c.pixel(x0 + x, y0 + y, drag_image_.pixel(x, y));
}

// mouse ------------------------------------------------------------------------------------------

void TreeView::mouseDown(const MouseEvent &e) {
  if (edit_) {
    // a click ends the editing
    endEditLabel(false);
    setFocus();
    return;
  }
  if (e.button == MouseButton::Right) {
    press_ = PressRight;
    press_pos_ = e.pos;
    press_hit_ = hitTest(e.pos);
    return;
  }
  if (e.button != MouseButton::Left)
    return;
  setFocus();
  const Hit h = hitTest(e.pos);
  // the pressed item is highlighted, but not for its check box, which does not select it
  if (h.item && (h.flags & (TVHT_ONITEMICON | TVHT_ONITEMLABEL))) {
    focused_ = h.item;
    update();
  }
  const bool track = (h.flags & TVHT_ONITEM) && !(style() & TVS_DISABLEDRAGDROP);
  press_label_edit_ = (style() & TVS_EDITLABELS) && (h.flags & TVHT_ONITEMLABEL) && h.item == selected_;
  stopEditTimer();
  if (!track) {
    if (onClick && onClick(h))
      return;
    if (h.flags & TVHT_ONITEMBUTTON)
      toggle(h.item, true);
    return;
  }
  press_ = PressLeft;
  press_pos_ = e.pos;
  press_hit_ = h;
}

void TreeView::finishClick() {
  // the button went up without a drag: NM_CLICK, then the selection or the label editing
  const Hit h = press_hit_;
  press_ = PressNone;
  if (onClick && onClick(h))
    return;
  if (!h.item)
    return;
  if (press_label_edit_) {
    startEditTimer();
  } else if (h.flags & (TVHT_ONITEMICON | TVHT_ONITEMLABEL)) {
    TreeItem *old = selected_;
    select(h.item, TVC_BYMOUSE);
    // TVS_SINGLEEXPAND: the new item opens, the old one closes
    if ((style() & TVS_SINGLEEXPAND) && selected_ == h.item) {
      if (old && old != h.item && !isDescendant(old, h.item))
        collapseItem(old, true);
      expandItem(h.item, true);
    }
  } else {
    focused_ = selected_;
    update();
  }
}

void TreeView::mouseMove(const MouseEvent &e) {
  if (drag_ != DragNone) {
    drag_pos_ = e.pos;
    drag_mods_ = e.mods;
    update();
    if (onDragMove)
      onDragMove(e.pos);
    return;
  }
  if (press_ == PressNone)
    return;
  if (abs(e.pos.x - press_pos_.x) <= DRAG_DISTANCE && abs(e.pos.y - press_pos_.y) <= DRAG_DISTANCE)
    return;
  // the mouse left the drag rectangle: a drag begins
  const bool right = press_ == PressRight;
  press_ = PressNone;
  if (!press_hit_.item) {
    return;
  }
  focused_ = selected_;
  drag_ = right ? DragRight : DragLeft;
  drag_pos_ = e.pos;
  drag_image_ = Image();
  update();
  if (onBeginDrag)
    onBeginDrag(press_hit_.item, press_pos_, right);
  else
    endDrag();
}

void TreeView::mouseUp(const MouseEvent &e) {
  if (drag_ != DragNone) {
    if ((drag_ == DragLeft) != (e.button == MouseButton::Left))
      return;
    drag_mods_ = e.mods;
    drag_ = DragNone;
    drag_image_ = Image();
    update();
    if (onDragEnd)
      onDragEnd(e.pos, false);
    return;
  }
  if (press_ == PressLeft && e.button == MouseButton::Left) {
    finishClick();
    return;
  }
  if (press_ == PressRight && e.button == MouseButton::Right) {
    press_ = PressNone;
    setFocus();
    if (onRightClick && onRightClick())
      return;
    if (onContextMenu)
      onContextMenu(e.pos);
  }
}

void TreeView::endDrag() {
  if (drag_ == DragNone)
    return;
  drag_ = DragNone;
  drag_image_ = Image();
  update();
}

void TreeView::captureLost() {
  if (drag_ != DragNone) {
    drag_ = DragNone;
    drag_image_ = Image();
    update();
    if (onDragEnd)
      onDragEnd(drag_pos_, true);
  }
  press_ = PressNone;
  focused_ = selected_;
  update();
}

void TreeView::mouseDoubleClick(const MouseEvent &e) {
  if (e.button != MouseButton::Left) {
    mouseDown(e);
    return;
  }
  Hit h = hitTest(e.pos);
  // on a check box it is a second click, which must not open the item or the selected one
  if (h.item && (h.flags & TVHT_ONITEMSTATEICON)) {
    mouseDown(e);
    return;
  }
  stopEditTimer();
  press_ = PressNone;
  if (!h.item)
    return;
  if (onDoubleClick && onDoubleClick())
    return;
  switch (h.flags) {
  case TVHT_ONITEMINDENT:
    if (!(style() & TVS_HASLINES))
      break;
    {
      // the double click on a line toggles the item the line belongs to
      int level = (toClient(e.pos).x + scroll_x_) / std::max(1, indent_);
      if (!(style() & TVS_LINESATROOT))
        level++;
      TreeItem *i = h.item;
      while (i->level_ > level && i->parent_)
        i = i->parent_;
      toggle(i, true);
    }
    break;
  case TVHT_ONITEMLABEL:
  case TVHT_ONITEMICON:
  case TVHT_ONITEMBUTTON: toggle(h.item, true); break;
  default: break;
  }
}

void TreeView::mouseWheel(Point, int delta) {
  if (edit_)
    endEditLabel(false);
  if ((delta < 0 && wheel_rest_ < 0) || (delta > 0 && wheel_rest_ > 0))
    wheel_rest_ += delta;
  else
    wheel_rest_ = delta;
  const int lines = WHEEL_LINES * wheel_rest_ / 120;
  if (!lines)
    return;
  wheel_rest_ -= lines * 120 / WHEEL_LINES;
  scrollTo(top_ - lines);
}

// keyboard ---------------------------------------------------------------------------------------

bool TreeView::keyDown(const KeyEvent &e) {
  if (onKeyDown)
    onKeyDown(e.key);
  TreeItem *cur = selected_;
  if (!cur)
    return e.key == VK_UP || e.key == VK_DOWN || e.key == VK_LEFT || e.key == VK_RIGHT;
  TreeItem *next = nullptr;
  switch (e.key) {
  case VK_UP: next = listItem(cur, -1); break;
  case VK_DOWN: next = listItem(cur, 1); break;
  case VK_HOME: next = listItem(cur, -(1 << 30)); break;
  case VK_END: next = listItem(cur, 1 << 30); break;
  case VK_PRIOR: next = listItem(cur, -std::max(1, visibleCount())); break;
  case VK_NEXT: next = listItem(cur, std::max(1, visibleCount())); break;
  case VK_LEFT:
    if (cur->expanded_ && hasChildren(cur))
      collapseItem(cur, true);
    else
      next = cur->parent_;
    break;
  case VK_RIGHT:
    if (hasChildren(cur)) {
      if (!cur->expanded_)
        expandItem(cur, true);
      else
        next = cur->children_.front().get();
    }
    break;
  case VK_BACK: next = cur->parent_; break;
  case VK_ADD:
    expandItem(cur, true);
    break;
  case VK_SUBTRACT:
    collapseItem(cur, true);
    break;
  case VK_MULTIPLY: {
    std::function<void(TreeItem *)> all = [&](TreeItem *i) {
      expandItem(i, true);
      for (size_t k = 0; k < i->children_.size(); k++)
        all(i->children_[k].get());
    };
    all(cur);
    break;
  }
  case VK_F2:
    if (style() & TVS_EDITLABELS)
      editLabel(cur);
    return true;
  default: return false;
  }
  if (next && next != cur)
    select(next, TVC_BYKEYBOARD);
  return true;
}

bool TreeView::charInput(uint32_t ch) {
  if (!searchChar(ch))
    return false;
  // type-ahead: characters typed in quick succession search for a prefix, a single character
  // steps through the items that start with it
  const double now = App::time();
  const bool cont = now - search_time_ < SEARCH_DELAY;
  search_time_ = now;
  const uint32_t lc = lowerChar(ch);
  bool repeat_char = false;
  if (cont) {
    repeat_char = search_.size() >= 1 && std::all_of(search_.begin(), search_.end(), [&](char32_t s) { return s == lc; });
    search_ += (char32_t)lc;
  } else {
    search_ = std::u32string(1, (char32_t)lc);
  }
  const auto &l = shownItems();
  if (l.empty())
    return true;
  auto matches = [&](const TreeItem *i, const std::u32string &prefix) {
    std::u32string t;
    for (size_t k = 0; k < i->text_.size();)
      t += (char32_t)lowerChar(decodeUtf8(i->text_, k));
    return t.compare(0, prefix.size(), prefix) == 0;
  };
  const std::u32string first(1, (char32_t)lc);
  const bool single = search_.size() == 1 || repeat_char;
  const std::u32string &key = single ? first : search_;
  const int n = (int)l.size();
  const int start = selected_ && selected_->order_ >= 0 ? selected_->order_ : -1;
  TreeItem *found = nullptr;
  for (int k = 0; k < n; k++) {
    // a single character moves on from the selection, a longer prefix may stay on it
    const int i = ((single ? start + 1 : std::max(start, 0)) + k) % n;
    if (matches(l[i], key)) {
      found = l[i];
      break;
    }
  }
  if (found && found != selected_)
    select(found, TVC_BYKEYBOARD);
  return true;
}

void TreeView::focusIn() {
  // TREEVIEW_SetFocus: without a selection the first visible item gets selected
  if (!selected_)
    if (TreeItem *first = firstVisible())
      select(first, TVC_UNKNOWN);
  update();
}

void TreeView::focusOut() {
  press_ = PressNone;
  update();
}

// label editing ----------------------------------------------------------------------------------

void TreeView::startEditTimer() {
  stopEditTimer();
  TreeItem *item = press_hit_.item;
  edit_timer_ = App::startTimer(App::doubleClickTime(), [this, item] {
    edit_timer_ = 0;
    if (item == selected_)
      editLabel(item);
  }, false);
}

void TreeView::stopEditTimer() {
  if (edit_timer_)
    App::stopTimer(edit_timer_);
  edit_timer_ = 0;
}

void TreeView::editLabel(TreeItem *item) {
  if (!item || edit_)
    return;
  stopEditTimer();
  if (item != selected_ && !select(item, TVC_UNKNOWN))
    return;
  if (onBeginLabelEdit && onBeginLabelEdit(item))
    return;
  ensureVisible(item);
  edit_item_ = item;
  // an edit control with a border over the label, as wide as the text plus some room
  const Rect lr = itemRect(item, true);
  const Font &f = itemFont(item);
  const int avg = f.metrics().avg_char_width;
  const int w = std::max(f.textWidth(item->text_) + avg * 2 + 8, avg * 4);
  edit_ = new Edit(this, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 0);
  edit_->setFont(itemFontPtr(item));
  edit_->setGeometry(Rect(lr.left, lr.top, std::min(lr.left + w, clientRect().right), lr.bottom));
  edit_->setText(item->text_);
  edit_->selectAll();
  std::weak_ptr<int> alive = alive_;
  edit_->keyFilter = [this, alive](const KeyEvent &e) {
    if (e.key == VK_RETURN || e.key == VK_ESCAPE) {
      const bool cancel = e.key == VK_ESCAPE;
      App::post([this, alive, cancel] {
        if (!alive.expired())
          endEditLabel(cancel);
      });
      return true;
    }
    return false;
  };
  edit_->onFocusLost = [this, alive] {
    App::post([this, alive] {
      if (!alive.expired())
        endEditLabel(false);
    });
  };
  edit_->setFocus();
  update();
}

void TreeView::endEditLabel(bool cancel) {
  if (!edit_)
    return;
  Edit *edit = edit_;
  TreeItem *item = edit_item_;
  edit_ = nullptr;
  edit_item_ = nullptr;
  const std::string text = edit->text();
  const bool had_focus = edit->hasFocus();
  edit->onFocusLost = nullptr;
  edit->keyFilter = nullptr;
  // deleted later: this may run inside the edit control's own handlers
  edit->hide();
  std::weak_ptr<int> alive = alive_;
  App::post([edit, alive] {
    if (!alive.expired())
      delete edit;
  });
  if (had_focus)
    setFocus();
  bool take = false;
  if (onEndLabelEdit)
    take = onEndLabelEdit(item, cancel ? nullptr : &text);
  if (take && !cancel)
    setItemText(item, text);
  update();
}

} // namespace ui
