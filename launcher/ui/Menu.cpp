#include "Menu.h"
#include "Theme.h"

#include "Canvas.h"
#include "Color.h"
#include "Font.h"
#include "Window.h"

#include <algorithm>

namespace ui {

namespace {

// Popup menu geometry (Tahoma 8, MenubarOptions.png / MenubarHelp.png): a 1 pixel border and 2
// pixels of space around the items; the text 20 pixels from the left; 44 pixels wider than the
// widest text
constexpr int FRAME = 3, TEXT_X = 20, EXTRA_WIDTH = 44, SEPARATOR_HEIGHT = 9;
// The item height is the font height and 4; the text 1 pixel below the item's top
constexpr int ITEM_EXTRA = 4, TEXT_Y = 1;
// Menu bar: an item is its text and 12 pixels; the text 2 pixels below the top; the highlight
// leaves out the last 2 pixels of the item
constexpr int BAR_ITEM_EXTRA = 12, BAR_TEXT_Y = 2, BAR_HIGHLIGHT_CUT = 2;

// The drop shadow (CS_DROPSHADOW) right of and below a popup menu: each pixel below it becomes
// round(value * m / 255) with these m. Starts 5 pixels below the menu's top and right of its
// left; fitted exactly to the screenshots.
constexpr int SHADOW = 5;
const uint8_t shadow_edge[SHADOW] = {142, 171, 212, 241, 252};
// right edge, the 5 rows from 5 pixels below the top [row][column right of the menu]
const uint8_t shadow_top_right[SHADOW][SHADOW] = {{242, 246, 250, 253, 254},
                                                  {217, 227, 241, 250, 254},
                                                  {180, 199, 227, 245, 253},
                                                  {155, 180, 217, 242, 253},
                                                  {144, 172, 213, 241, 252}};
// below the bottom right corner [row below the menu][column right of the menu]
const uint8_t shadow_bottom_right[SHADOW][SHADOW] = {{155, 180, 217, 242, 253},
                                                     {180, 199, 227, 245, 253},
                                                     {217, 227, 241, 250, 254},
                                                     {242, 246, 250, 253, 254},
                                                     {253, 253, 254, 254, 255}};
// bottom edge, the 5 columns from 5 pixels right of the left [row below the menu][column]
const uint8_t shadow_bottom_left[SHADOW][SHADOW] = {{242, 217, 180, 155, 144},
                                                    {246, 227, 199, 180, 172},
                                                    {250, 241, 227, 217, 213},
                                                    {253, 250, 245, 242, 241},
                                                    {254, 254, 253, 253, 252}};

void darken(Canvas &c, int x, int y, int m) {
  if (m >= 255 || !c.clipRect().contains({x, y}))
    return;
  const Color p = c.pixelAt(x, y);
  auto ch = [m](int v) { return (v * m + 127) / 255; };
  c.pixel(x, y, rgb(ch(red(p)), ch(green(p)), ch(blue(p))));
}

uint32_t lowerAscii(uint32_t cp) { return cp >= 'A' && cp <= 'Z' ? cp + 32 : cp; }

} // namespace

// PopupMenu --------------------------------------------------------------------------------------

PopupMenu::PopupMenu(std::vector<MenuItem> items, std::shared_ptr<Font> font) : items_(std::move(items)), font_(std::move(font)) {
  int text_w = 0, h = 0;
  for (const MenuItem &it : items_) {
    if (it.separator) {
      h += SEPARATOR_HEIGHT;
      continue;
    }
    text_w = std::max(text_w, font_->textWidth(stripMnemonic(it.text)));
    h += font_->height() + ITEM_EXTRA;
  }
  menu_w_ = text_w + EXTRA_WIDTH;
  menu_h_ = h + 2 * FRAME;
  resize({menu_w_ + SHADOW, menu_h_ + SHADOW});
  hide();
}

void PopupMenu::open(Window *w, Point pos, Widget *anchor, std::function<void()> on_closed) {
  setGeometry(Rect::at(pos, {menu_w_ + SHADOW, menu_h_ + SHADOW}));
  w->openPopup(this, std::move(on_closed), anchor, true);
}

void PopupMenu::track(Window *w, Point pos, std::vector<MenuItem> items, std::shared_ptr<Font> font, std::function<void(int)> done) {
  auto *m = new PopupMenu(std::move(items), std::move(font));
  const Size s = m->menuSize();
  // TPM_LEFTALIGN | TPM_TOPALIGN, flipped where the menu would leave the window
  if (pos.x + s.w > w->width() && pos.x - s.w >= 0)
    pos.x -= s.w;
  if (pos.y + s.h > w->height() && pos.y - s.h >= 0)
    pos.y -= s.h;
  auto chosen = std::make_shared<bool>(false);
  m->onCommand = [done, chosen](int id) {
    *chosen = true;
    if (done)
      done(id);
  };
  m->open(w, pos, nullptr, [done, chosen] {
    // after onCommand, which comes once the menu is closed
    App::post([done, chosen] {
      if (!*chosen && done)
        done(0);
    });
  });
}

Rect PopupMenu::itemRect(int index) const {
  int y = FRAME;
  for (int i = 0; i < (int)items_.size(); i++) {
    const int h = items_[i].separator ? SEPARATOR_HEIGHT : font_->height() + ITEM_EXTRA;
    if (i == index)
      return {FRAME, y, menu_w_ - FRAME, y + h};
    y += h;
  }
  return {};
}

int PopupMenu::itemAt(Point p) const {
  for (int i = 0; i < (int)items_.size(); i++)
    if (itemRect(i).contains(p))
      return i;
  return -1;
}

void PopupMenu::select(int index) {
  if (index == selected_)
    return;
  selected_ = index;
  update();
}

void PopupMenu::step(int direction) {
  const int n = (int)items_.size();
  int i = selected_;
  for (int k = 0; k < n; k++) {
    i = i < 0 ? (direction > 0 ? 0 : n - 1) : (i + direction + n) % n;
    if (!items_[i].separator) {
      select(i);
      return;
    }
  }
}

void PopupMenu::selectFirst() {
  selected_ = -1;
  step(1);
}

void PopupMenu::choose(int index) {
  if (index < 0 || index >= (int)items_.size() || items_[index].separator || items_[index].grayed)
    return;
  const int id = items_[index].id;
  auto command = onCommand;
  if (Window *w = window())
    w->closeAllPopups();
  if (command)
    command(id);
}

void PopupMenu::paintShadow(Canvas &c) {
  const int w = menu_w_, h = menu_h_;
  for (int j = 0; j < SHADOW; j++) {
    for (int y = SHADOW; y < 2 * SHADOW && y < h; y++)
      darken(c, w + j, y, shadow_top_right[y - SHADOW][j]);
    for (int y = 2 * SHADOW; y < h; y++)
      darken(c, w + j, y, shadow_edge[j]);
    for (int i = 0; i < SHADOW; i++)
      darken(c, w + j, h + i, shadow_bottom_right[i][j]);
  }
  for (int i = 0; i < SHADOW; i++) {
    for (int x = SHADOW; x < 2 * SHADOW && x < w; x++)
      darken(c, x, h + i, shadow_bottom_left[i][x - SHADOW]);
    for (int x = 2 * SHADOW; x < w; x++)
      darken(c, x, h + i, shadow_edge[i]);
  }
}

void PopupMenu::paint(Canvas &c) {
  paintShadow(c);
  const Rect m(0, 0, menu_w_, menu_h_);
  c.frame(m, sysColor(COLOR_BTNSHADOW));
  c.fill({1, 1, menu_w_ - 1, menu_h_ - 1}, sysColor(COLOR_MENU));
  if (themed()) {
    themeMarble(c, m);
    c.edge(m, EDGE_RAISED, BF_RECT);
  }
  for (int i = 0; i < (int)items_.size(); i++) {
    const MenuItem &it = items_[i];
    const Rect r = itemRect(i);
    if (it.separator) {
      c.hline(r.left + 1, r.right - 1, r.top + 3, sysColor(COLOR_BTNSHADOW));
      if (themed())
        c.hline(r.left + 1, r.right - 1, r.top + 4, sysColor(COLOR_BTNHIGHLIGHT));
      continue;
    }
    const bool sel = i == selected_;
    if (themed()) {
      // the selected item is a stone button
      if (sel)
        themeStone(c, r);
      themeText(c, *font_, stripMnemonic(it.text), {TEXT_X, r.top, r.right, r.bottom}, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX,
                !it.grayed);
      continue;
    }
    if (sel)
      c.fill(r, sysColor(COLOR_MENUHILIGHT));
    const Color text = it.grayed ? sysColor(COLOR_GRAYTEXT) : sel ? sysColor(COLOR_HIGHLIGHTTEXT) : sysColor(COLOR_MENUTEXT);
    c.text(*font_, TEXT_X, r.top + TEXT_Y, stripMnemonic(it.text), text);
  }
}

void PopupMenu::mouseDown(const MouseEvent &e) {
  // the shadow is not part of the menu
  if (!Rect(0, 0, menu_w_, menu_h_).contains(e.pos))
    if (Window *w = window())
      w->closeAllPopups();
}

void PopupMenu::mouseUp(const MouseEvent &e) {
  const int i = itemAt(e.pos);
  if (i >= 0)
    choose(i);
}

void PopupMenu::mouseMove(const MouseEvent &e) {
  const int i = itemAt(e.pos);
  select(i >= 0 && !items_[i].separator ? i : -1);
}

void PopupMenu::mouseLeave() { select(-1); }

bool PopupMenu::keyDown(const KeyEvent &e) {
  switch (e.key) {
  case VK_UP:
    step(-1);
    break;
  case VK_DOWN:
    step(1);
    break;
  case VK_RETURN:
    choose(selected_);
    break;
  case VK_ESCAPE: {
    auto escape = onEscape;
    if (Window *w = window())
      w->closePopup(this);
    if (escape)
      escape();
    break;
  }
  case VK_LEFT:
  case VK_RIGHT:
    if (onNavigate)
      onNavigate(e.key == VK_LEFT ? -1 : 1);
    break;
  default:
    break;
  }
  // the menu loop keeps all keys
  return true;
}

bool PopupMenu::charInput(uint32_t cp) {
  // mnemonics: the only item with it is chosen, else the next one selected
  const uint32_t ch = lowerAscii(cp);
  std::vector<int> found;
  for (int i = 0; i < (int)items_.size(); i++)
    if (!items_[i].separator && mnemonicOf(items_[i].text) == ch)
      found.push_back(i);
  if (found.size() == 1)
    choose(found[0]);
  else if (!found.empty()) {
    auto next = std::upper_bound(found.begin(), found.end(), selected_);
    select(next == found.end() ? found.front() : *next);
  }
  return true;
}

// MenuBar ----------------------------------------------------------------------------------------

MenuBar::MenuBar(std::vector<MenuItem> menus, std::shared_ptr<Font> font) : menus_(std::move(menus)), font_(std::move(font)) {}

MenuBar::~MenuBar() { closeMenu(); }

Rect MenuBar::itemRect(int index) const {
  int x = 0;
  for (int i = 0; i < (int)menus_.size(); i++) {
    const int w = font_->textWidth(stripMnemonic(menus_[i].text)) + BAR_ITEM_EXTRA;
    if (i == index)
      return {x, 0, x + w, HEIGHT - 1};
    x += w;
  }
  return {};
}

int MenuBar::itemAt(Point p) const {
  for (int i = 0; i < (int)menus_.size(); i++)
    if (itemRect(i).contains(p))
      return i;
  return -1;
}

void MenuBar::setHot(int index) {
  if (index == hot_)
    return;
  hot_ = index;
  update();
}

void MenuBar::paint(Canvas &c) {
  if (themed()) {
    themeMarble(c, {0, 0, width(), HEIGHT});
    c.hline(0, width(), HEIGHT - 2, sysColor(COLOR_BTNSHADOW));
    c.hline(0, width(), HEIGHT - 1, sysColor(COLOR_BTNHIGHLIGHT));
    for (int i = 0; i < (int)menus_.size(); i++) {
      const Rect r = itemRect(i);
      const Rect box(r.left, r.top, r.right, HEIGHT - 2);
      const bool open = i == open_index_;
      if (open || i == hot_)
        themeStone(c, box, open);
      themeText(c, *font_, stripMnemonic(menus_[i].text), box.offset(open, open), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX,
                !menus_[i].grayed);
    }
    return;
  }
  c.fill({0, 0, width(), HEIGHT - 1}, sysColor(COLOR_MENUBAR));
  c.hline(0, width(), HEIGHT - 1, sysColor(COLOR_3DHILIGHT));
  for (int i = 0; i < (int)menus_.size(); i++) {
    const Rect r = itemRect(i);
    const std::string label = stripMnemonic(menus_[i].text);
    const bool lit = i == open_index_ || i == hot_;
    if (lit)
      c.fill({r.left, r.top, r.right - BAR_HIGHLIGHT_CUT, r.bottom}, sysColor(COLOR_MENUHILIGHT));
    const Color text = menus_[i].grayed ? sysColor(COLOR_GRAYTEXT) : lit ? sysColor(COLOR_HIGHLIGHTTEXT) : sysColor(COLOR_MENUTEXT);
    // DT_CENTER
    c.text(*font_, r.left + (r.width() - font_->textWidth(label)) / 2, BAR_TEXT_Y, label, text);
  }
}

void MenuBar::openMenu(int index, bool select_first) {
  Window *w = window();
  if (!w || index < 0 || index >= (int)menus_.size())
    return;
  closeMenu();
  open_index_ = index;
  hot_ = index;
  auto *p = new PopupMenu(menus_[index].items, font_);
  popup_ = p;
  p->onCommand = [this](int id) {
    keyboard_mode_ = false;
    setHot(-1);
    auto command = onCommand;
    if (command)
      command(id);
  };
  p->onNavigate = [this](int direction) {
    const int n = (int)menus_.size();
    openMenu((open_index_ + direction + n) % n, true);
  };
  p->onEscape = [this, index] {
    // back to the bar, the item still selected
    keyboard_mode_ = true;
    setHot(index);
  };
  const Rect r = itemRect(index);
  p->open(w, mapToWindow({r.left, r.bottom}), this, [this, p] {
    if (popup_ != p)
      return;
    popup_ = nullptr;
    open_index_ = -1;
    if (!keyboard_mode_)
      hot_ = -1;
    update();
  });
  if (select_first)
    p->selectFirst();
  update();
}

void MenuBar::closeMenu() {
  if (!popup_)
    return;
  if (Window *w = window())
    w->closePopup(popup_);
  popup_ = nullptr;
  open_index_ = -1;
}

void MenuBar::cancelMode() {
  keyboard_mode_ = false;
  alt_alone_ = false;
  if (open_index_ < 0)
    setHot(-1);
}

void MenuBar::windowPressed() {
  alt_alone_ = false;
  if (keyboard_mode_ && open_index_ < 0)
    cancelMode();
}

bool MenuBar::handleKey(const KeyEvent &e, bool down) {
  // F10, or Alt pressed and released alone, enters and leaves the menu mode
  auto toggle = [&] {
    if (open_index_ >= 0 || keyboard_mode_) {
      closeMenu();
      cancelMode();
    } else if (!menus_.empty()) {
      keyboard_mode_ = true;
      setHot(0);
    }
  };
  if (!down) {
    if (e.key == VK_MENU && alt_alone_) {
      alt_alone_ = false;
      toggle();
      return true;
    }
    return false;
  }
  if (e.key == VK_MENU) {
    if (!e.repeat)
      alt_alone_ = true;
    return false;
  }
  alt_alone_ = false;
  if (e.key == VK_F10 && !(e.mods & (MOD_SHIFT | MOD_CONTROL | MOD_ALT))) {
    toggle();
    return true;
  }
  // an open menu has the keys
  if (open_index_ >= 0 || !keyboard_mode_)
    return false;
  const int n = (int)menus_.size();
  switch (e.key) {
  case VK_LEFT:
    setHot((hot_ - 1 + n) % n);
    break;
  case VK_RIGHT:
    setHot((hot_ + 1) % n);
    break;
  case VK_UP:
  case VK_DOWN:
  case VK_RETURN:
    openMenu(hot_, true);
    break;
  case VK_ESCAPE:
    cancelMode();
    break;
  default:
    break;
  }
  return true;
}

bool MenuBar::menuChar(uint32_t cp) {
  if (!keyboard_mode_ || open_index_ >= 0)
    return false;
  const uint32_t ch = lowerAscii(cp);
  for (int i = 0; i < (int)menus_.size(); i++)
    if (mnemonicOf(menus_[i].text) == ch) {
      openMenu(i, true);
      break;
    }
  return true;
}

void MenuBar::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  keyboard_mode_ = false;
  const int i = itemAt(e.pos);
  if (i < 0 || i == open_index_) {
    // a press on the open menu's item closes it
    closeMenu();
    setHot(i);
    return;
  }
  openMenu(i, false);
  // the items take the release (pressed on the bar, released on an item chooses it)
  if (Window *w = window())
    w->releaseCapture();
}

void MenuBar::mouseMove(const MouseEvent &e) {
  const int i = itemAt(e.pos);
  if (open_index_ >= 0) {
    if (i >= 0 && i != open_index_)
      openMenu(i, false);
  } else if (!keyboard_mode_ || i >= 0) {
    setHot(i);
  }
}

void MenuBar::mouseLeave() {
  if (open_index_ < 0 && !keyboard_mode_)
    setHot(-1);
}

} // namespace ui
