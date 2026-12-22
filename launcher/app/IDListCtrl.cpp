#include "IDListCtrl.h"
#include "Theme.h"

#include "DefinitionDB.h"
#include "IDSelectDlg.h"
#include "Menu.h"
#include "Res.h"
#include "ScrollBar.h"
#include "Window.h"

#include <algorithm>

using namespace ui;

namespace {

// sounds of the list (0x48fc70: 7002 insert, 0x48fc78: 7003 +/-) and the slider (7006 / 7007)
constexpr int SOUND_INSERT = 7002, SOUND_COUNT = 7003, SOUND_SLIDE = 7006, SOUND_RANGE = 7007;

void replacePlaceholder(Control *self, Control *placeholder) {
  self->setGeometry(placeholder->geometry());
  self->setFont(placeholder->fontPtr());
  self->setId(placeholder->id());
  self->setVisible(placeholder->isVisibleFlag());
  self->setEnabled(placeholder->isEnabledFlag());
  placeholder->hide();
}

} // namespace

int mapRange(int v, int a0, int a1, int b0, int b1) {
  if (a1 == a0)
    return b0;
  const double d = double(v - a0) * double(b1 - b0) / double(a1 - a0) + double(b0);
  const int t = (int)d;
  return d - t >= 0.5 ? t + 1 : t;
}

static int boundBy(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; } // 0x42b4d0

// ======================================================================================= ScenSlider

ScenSlider::ScenSlider(Control *placeholder) : Control(placeholder->parent(), WS_CHILD | WS_VISIBLE | WS_TABSTOP) {
  // 0x402d30
  color_ = sysColor(COLOR_BTNFACE);
  color_focus_ = sysColor(COLOR_HIGHLIGHT);
  replacePlaceholder(this, placeholder);
  // 0x403370: the control is made 2 * thumb half width high
  resize({width(), 2 * half_});
  setFocusable(true);
  setTabStop(true);
}

void ScenSlider::resized() {
  setValue(value_);
  setRnd(rnd_value_);
}

void ScenSlider::setSVal(const Scen::SVal &v) {
  min_ = v.min;
  max_ = v.max;
  value_ = v.std;
  rnd_value_ = v.rnd;
}

void ScenSlider::setValue(int v) {
  value_ = v;
  thumb_ = std::max(mapRange(boundBy(v, min_, max_), min_, max_, half_, width() - half_), half_);
  update();
}

int ScenSlider::value() const { return mapRange(thumb_, half_, width() - half_, min_, max_); }

void ScenSlider::setRnd(int r) {
  rnd_value_ = r;
  span_ = mapRange(boundBy(r, rnd_min_, rnd_max_), rnd_min_, rnd_max_, 0, width());
  update();
}

int ScenSlider::rnd() const { return mapRange(span_, 0, width(), rnd_min_, rnd_max_); }

void ScenSlider::applyColor(uint32_t color) {
  setValue(value_);
  setRnd(rnd_value_);
  if (color) {
    color_ = color_focus_ = fromColorRef(color);
    bg_ = rgb(255, 255, 255);
  }
}

void ScenSlider::attachList(IDListBox *list) {
  // 0x403690
  value_ = 0;
  rnd_value_ = 0;
  applyColor(0);
  sound_ = false;
  rnd_drag_ = false;
  list_ = list;
}

void ScenSlider::paintClient(Canvas &c, const Rect &client) {
  // 0x402fe0
  const Rect thumb(thumb_ - half_, 0, thumb_ + half_, client.height());
  if (list_) {
    // the scroll bar of a list: the stone texture on the dark marble like all scroll bars of this
    // port (gray in the original)
    c.tile(res::bitmap(1020), client);
    c.edge(client, EDGE_SUNKEN, BF_RECT);
    if (isEnabled()) {
      const Image &stone = res::bitmap(1006);
      const auto state = c.save();
      c.clip(thumb);
      c.tile(stone, thumb, {thumb.left + (thumb.width() - stone.width()) / 2, (thumb.height() - stone.height()) / 2});
      c.restore(state);
      c.edge(thumb, EDGE_RAISED, BF_RECT);
      if (hasFocus())
        c.focusRect(thumb.inflated(-1, -1));
    }
    return;
  }
  const Color fg = hasFocus() ? color_focus_ : color_;
  if (isEnabled())
    c.fill(client, bg_);
  else
    themeMarble(c, client);
  c.edge(client, EDGE_SUNKEN, BF_RECT);
  if (!isEnabled())
    return;
  int bar_left = thumb.left - span_;
  if (bar_left < 4)
    bar_left = 3;
  const Rect bar(bar_left, 3, std::min(thumb.right + span_, client.width() - 3), client.height() - 3);
  if (bar.right > bar.left)
    c.fill(bar, fg);
  themeStone(c, thumb);
  if (hasFocus())
    c.focusRect(thumb.inflated(-1, -1));
}

void ScenSlider::mouseDown(const MouseEvent &e) {
  // 0x403330: capture and track
  if (e.button != MouseButton::Middle)
    track(e.button == MouseButton::Left, e.button == MouseButton::Right, e.pos.x);
}

void ScenSlider::mouseUp(const MouseEvent &) {}

void ScenSlider::mouseMove(const MouseEvent &e) {
  if (window() && window()->captureWidget() == this)
    track(e.left_down, e.right_down, e.pos.x);
}

void ScenSlider::track(bool left, bool right, int x) {
  // 0x403170
  if (left) {
    setFocus();
    const int old = thumb_;
    thumb_ = boundBy(x, half_, width() - half_);
    span_ = 0;
    value_ = value();
    rnd_value_ = rnd();
    update();
    notifyChanged();
    if (thumb_ / 10 != old / 10 && sound_)
      Scen::playSound(SOUND_SLIDE);
  } else if (right && rnd_drag_) {
    setFocus();
    span_ = x > thumb_ + half_ ? x - half_ - thumb_ : x < thumb_ - half_ ? thumb_ - half_ - x : 0;
    span_ = boundBy(span_, 0, width());
    rnd_value_ = rnd();
    update();
    notifyChanged();
    if (sound_)
      Scen::playSound(SOUND_RANGE);
  }
}

bool ScenSlider::keyDown(const KeyEvent &e) {
  // 0x403430: left / right move the thumb by 2 pixels, up / down change the random range
  switch (e.key) {
  case VK_LEFT:
  case VK_RIGHT:
    span_ = 0;
    thumb_ += e.key == VK_LEFT ? -2 : 2;
    break;
  case VK_UP:
  case VK_DOWN:
    if (!rnd_drag_)
      return true;
    span_ += e.key == VK_UP ? 2 : -2;
    break;
  default: return Control::keyDown(e);
  }
  thumb_ = boundBy(thumb_, half_, width() - half_);
  span_ = boundBy(span_, 0, width());
  value_ = value();
  rnd_value_ = rnd();
  update();
  notifyChanged();
  return true;
}

void ScenSlider::notifyChanged() {
  // 0x403620: WM_COMMAND code 7 to the list box or the parent
  if (list_)
    list_->scrolledTo();
  if (onChanged)
    onChanged();
}

// ======================================================================================= IDListBox

IDListBox::IDListBox(Control *placeholder)
    : Control(placeholder->parent(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, WS_EX_CLIENTEDGE) {
  replacePlaceholder(this, placeholder);
  // 0x4197b0: height = item height + 4 (border)
  resize({width(), ITEM_H + 4});
  setFocusable(true);
  setTabStop(true);
}

void IDListBox::init(uint32_t category, int caption_id, const DefinitionDB *defs, IDListButtons *buttons, ScenSlider *scroll) {
  defs_ = defs;
  category_ = category;
  caption_ = res::str(caption_id);
  refill();
  if (buttons)
    buttons->setList(this);
  if (scroll)
    setScroll(scroll);
}

void IDListBox::setScroll(ScenSlider *scroll) {
  scroll_ = scroll;
  scroll_->attachList(this);
  updateScroll();
}

void IDListBox::setList(const Scen::IDList &list) {
  list_ = list;
  if (defs_)
    list_.consolidateValids(*defs_);
  refill();
}

void IDListBox::refill() {
  // 0x419820: one item per used slot, item data = slot index
  sel_.assign(list_.numIDs(), false);
  top_ = caret_ = anchor_ = 0;
  update();
  updateScroll();
}

int IDListBox::visibleCount() const { return clientRect().width() / 0x30 + 2; } // sic: 48 pixel columns

void IDListBox::updateScroll() {
  // 0x41a5f0: the scroll bar is only shown if the items don't fit
  if (scroll_)
    scroll_->setVisible(isVisibleFlag() && itemCount() > visibleCount());
}

void IDListBox::scrolledTo() {
  // 0x41a4a0: LB_SETTOPINDEX(pos * (count - visible) / 100)
  if (!scroll_)
    return;
  top_ = std::clamp(scroll_->value() * (itemCount() - visibleCount()) / 100, 0, std::max(0, itemCount() - 1));
  update();
}

void IDListBox::selChanged() {
  // 0x41a550: the scroll bar follows the top index
  const int range = itemCount() - visibleCount();
  if (scroll_ && range != 0)
    scroll_->setValue(top_ * 100 / range);
}

int IDListBox::itemAt(Point p) const {
  const Rect c = clientRect();
  if (!c.contains(p))
    return -1;
  const int i = top_ + (p.x - c.left) / COLUMN_W;
  return i < itemCount() ? i : -1;
}

std::vector<int> IDListBox::selection() const {
  std::vector<int> out;
  for (int i = 0; i < itemCount(); ++i)
    if (sel_[i])
      out.push_back(i);
  return out;
}

void IDListBox::select(int index) {
  std::fill(sel_.begin(), sel_.end(), false);
  if (index < 0 || index >= itemCount())
    return;
  sel_[index] = true;
  anchor_ = index;
  setCaret(index, false);
  update();
}

void IDListBox::selectRange(int a, int b) {
  for (int k = std::min(a, b); k <= std::max(a, b) && k < itemCount(); ++k)
    sel_[k] = true;
}

void IDListBox::setCaret(int index, bool ensure_visible) {
  caret_ = std::clamp(index, 0, std::max(0, itemCount() - 1));
  if (ensure_visible && itemCount() > 0) {
    const int cols = std::max(1, clientRect().width() / COLUMN_W);
    if (caret_ < top_)
      top_ = caret_;
    else if (caret_ >= top_ + cols)
      top_ = caret_ - cols + 1;
  }
}

void IDListBox::clampTop() {
  top_ = std::clamp(top_, 0, std::max(0, itemCount() - 1));
  caret_ = std::clamp(caret_, 0, std::max(0, itemCount() - 1));
  update();
  updateScroll();
}

void IDListBox::paintClient(Canvas &c, const Rect &client) {
  // reflected WM_CTLCOLOR (0x419790): white, light gray when disabled
  c.fill(client, isEnabled() ? rgb(255, 255, 255) : rgb(0xC0, 0xC0, 0xC0));
  const bool focus = hasFocus();
  for (int i = top_; i < itemCount(); ++i) {
    const Rect r = Rect::xywh((i - top_) * COLUMN_W, 0, COLUMN_W, ITEM_H);
    if (r.left >= client.right)
      break;
    // DrawItem (0x419510)
    const Color back = !sel_[i] ? rgb(255, 255, 255) : focus ? sysColor(COLOR_HIGHLIGHT) : sysColor(COLOR_BTNFACE);
    c.fill(r, back);
    if (defs_)
      if (const Def *d = defs_->byId(list_.getID(i)))
        c.blitAlpha(d->picture, r.left, r.top);
    if (show_counts_) {
      const std::string text = std::to_string(list_.getCount(i)) + "x";
      const int x = r.left + r.width() / 2 - font().textWidth(text) / 2;
      c.text(font(), x, r.bottom - font().height(), text, sel_[i] && focus ? rgb(255, 255, 255) : rgb(0, 0, 0));
    }
    if (focus && i == caret_)
      c.focusRect(r);
  }
  if (focus && itemCount() == 0)
    c.focusRect(Rect(0, 0, COLUMN_W, ITEM_H));
}

void IDListBox::mouseDown(const MouseEvent &e) {
  setFocus();
  if (e.button != MouseButton::Left)
    return; // the context menu selects
  const int i = itemAt(e.pos);
  if (i < 0)
    return;
  // LBS_EXTENDEDSEL
  if (e.mods & MOD_SHIFT) {
    if (!(e.mods & MOD_CONTROL))
      std::fill(sel_.begin(), sel_.end(), false);
    selectRange(anchor_, i);
  } else if (e.mods & MOD_CONTROL) {
    sel_[i] = !sel_[i];
    anchor_ = i;
  } else {
    std::fill(sel_.begin(), sel_.end(), false);
    sel_[i] = true;
    anchor_ = i;
    dragging_ = true;
  }
  setCaret(i, false);
  update();
  selChanged();
}

void IDListBox::mouseMove(const MouseEvent &e) {
  // dragging extends the selection
  const int i = itemAt(e.pos);
  if (!dragging_ || !e.left_down || i < 0 || i == caret_)
    return;
  std::fill(sel_.begin(), sel_.end(), false);
  selectRange(anchor_, i);
  setCaret(i, false);
  update();
}

void IDListBox::mouseUp(const MouseEvent &e) {
  dragging_ = false;
  // the pages forward WM_CONTEXTMENU of their lists to 0x419ff0
  if (e.button == MouseButton::Right && rect().contains(e.pos))
    showContextMenu(e.pos);
}

bool IDListBox::charInput(uint32_t c) {
  // the keys of the number pad and the main keyboard
  if (c == '+')
    increase();
  else if (c == '-')
    decrease();
  else
    return false;
  return true;
}

bool IDListBox::keyDown(const KeyEvent &e) {
  // 0x4198a0
  int target = -1;
  switch (e.key) {
  case VK_PRIOR: moveSelected(-1); return true;
  case VK_NEXT: moveSelected(1); return true;
  case VK_INSERT: insert(); return true;
  case VK_DELETE: removeSelected(); return true;
  case VK_APPS: showContextMenu({(caret_ - top_) * COLUMN_W + COLUMN_W / 2, ITEM_H / 2}); return true;
  // default list box navigation
  case VK_LEFT:
  case VK_UP: target = caret_ - 1; break;
  case VK_RIGHT:
  case VK_DOWN: target = caret_ + 1; break;
  case VK_HOME: target = 0; break;
  case VK_END: target = itemCount() - 1; break;
  case VK_SPACE:
    if (itemCount() > 0) {
      sel_[caret_] = !sel_[caret_];
      update();
      selChanged();
    }
    return true;
  default: return Control::keyDown(e);
  }
  if (itemCount() == 0)
    return true;
  target = std::clamp(target, 0, itemCount() - 1);
  if (!(e.mods & MOD_CONTROL)) {
    std::fill(sel_.begin(), sel_.end(), false);
    if (e.mods & MOD_SHIFT) {
      selectRange(anchor_, target);
    } else {
      sel_[target] = true;
      anchor_ = target;
    }
  }
  setCaret(target);
  update();
  selChanged();
  return true;
}

void IDListBox::showContextMenu(Point local) {
  // 0x419ff0
  if (!isEnabled())
    return;
  const int i = itemAt(local);
  if (i >= 0 && !sel_[i])
    select(i); // 0x419ac0: only the item under the cursor
  // 0x419a80: definition of the caret item
  const Def *def = defs_ && itemCount() > 0 ? defs_->byId(list_.getID(caret_)) : nullptr;
  const std::string what = selection().size() < 2 ? (def ? def->name : "") : res::str(51006);
  std::vector<MenuItem> items(5);
  items[0].text = "+ " + what, items[0].id = 1 + Plus, items[0].grayed = !def;
  items[1].text = "-  " + what, items[1].id = 1 + Minus, items[1].grayed = !def;
  items[2].separator = true;
  items[3].text = res::str(51005), items[3].id = 1 + Insert;
  items[4].text = res::str(51003), items[4].id = 1 + Delete, items[4].grayed = !def;
  PopupMenu::track(window(), mapToWindow(local), items, res::menuFont(), [this](int id) {
    if (id)
      action((Action)(id - 1));
  });
}

void IDListBox::action(Action a) {
  switch (a) {
  case Plus: increase(); break;
  case Minus: decrease(); break;
  case Insert: insert(); break;
  case Delete: removeSelected(); break;
  case MoveLeft: moveSelected(-1); break;
  case MoveRight: moveSelected(1); break;
  }
}

void IDListBox::increase() {
  // 0x419b20
  const std::vector<int> s = selection();
  if (s.empty())
    return;
  for (int i : s) {
    const Def *d = defs_ ? defs_->byId(list_.getID(i)) : nullptr;
    int count = list_.getCount(i);
    if (count + 1 <= (d ? d->maxUserSelect : 10))
      ++count;
    list_.setCount(i, show_counts_ ? count : 0);
  }
  update();
  Scen::playSound(SOUND_COUNT);
}

void IDListBox::decrease() {
  // 0x419c20: counts down, items reaching 0 are removed
  const std::vector<int> s = selection();
  if (s.empty())
    return;
  for (auto it = s.rbegin(); it != s.rend(); ++it) {
    const int count = show_counts_ ? list_.getCount(*it) - 1 : 0;
    if (count > 0) {
      list_.setCount(*it, count);
    } else {
      list_.deleteItem(*it);
      sel_.erase(sel_.begin() + *it);
    }
  }
  clampTop();
  Scen::playSound(SOUND_COUNT);
}

void IDListBox::insert() {
  // 0x419d40: object selection, the selected objects are added and clamped to MaxUserSelect
  Scen::playSound(SOUND_INSERT);
  if (!defs_)
    return;
  IDSelectDlg dlg(window(), category_, caption_, defs_);
  if (dlg.exec() != IDOK)
    return;
  list_.add(dlg.selected());
  for (int i = 0; i < Scen::IDList::Size; ++i)
    if (const Def *d = defs_->byId(list_.getID(i)))
      list_.setCount(i, std::min(list_.getCount(i), d->maxUserSelect));
  list_.sortByCategory(*defs_);
  refill();
}

void IDListBox::removeSelected() {
  // 0x419ef0
  const std::vector<int> s = selection();
  for (auto it = s.rbegin(); it != s.rend(); ++it) {
    list_.deleteItem(*it);
    sel_.erase(sel_.begin() + *it);
  }
  clampTop();
}

void IDListBox::moveSelected(int dir) {
  // 0x41a260: swaps the selected items with their neighbours; 0x41a3c0: the selection follows
  const std::vector<int> s = selection();
  const int count = itemCount();
  if (s.empty())
    return;
  if (dir < 0) {
    for (int i : s) {
      if (i == 0)
        break;
      list_.swapItems(i, i - 1);
    }
    if (!sel_[0])
      for (int k = 0; k < count; ++k)
        sel_[k] = k + 1 < count && sel_[k + 1];
  } else {
    for (auto it = s.rbegin(); it != s.rend(); ++it) {
      if (*it + 1 >= count)
        break;
      list_.swapItems(*it, *it + 1);
    }
    if (!sel_[count - 1])
      for (int k = count - 1; k >= 0; --k)
        sel_[k] = k > 0 && sel_[k - 1];
  }
  update();
}

// ======================================================================================= IDListButtons

IDListButtons::IDListButtons(Control *placeholder) : Control(placeholder->parent()) {
  replacePlaceholder(this, placeholder);
  resize({0x17, 0x34}); // 0x419230
}

void IDListButtons::paintClient(Canvas &c, const Rect &) { c.blit(res::bitmap(1014), 0, 0); } // 0x419160

void IDListButtons::mouseDown(const MouseEvent &e) {
  // 0x4191d0: upper third "+", middle "-", lower the object selection
  if (!list_ || e.button != MouseButton::Left)
    return;
  const int part = std::clamp(e.pos.y * 3 / std::max(1, height()), 0, 2);
  list_->action(part == 0 ? IDListBox::Plus : part == 1 ? IDListBox::Minus : IDListBox::Insert);
}
