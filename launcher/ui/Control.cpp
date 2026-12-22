#include "Control.h"
#include "Theme.h"
#include "ScrollBar.h"
#include "Window.h"

namespace ui {

// Control ----------------------------------------------------------------------------------------

namespace {
std::shared_ptr<Font> &defaultFontRef() {
  static std::shared_ptr<Font> f;
  return f;
}
} // namespace

Control::Control(Widget *parent, uint32_t style, uint32_t exstyle) : Widget(parent), style_(style), exstyle_(exstyle) {
  setVisible(style & WS_VISIBLE);
  setEnabled(!(style & WS_DISABLED));
  setTabStop(style & WS_TABSTOP);
  setGroupStart(style & WS_GROUP);
}

void Control::setStyle(uint32_t style) {
  style_ = style;
  setTabStop(style & WS_TABSTOP);
  setGroupStart(style & WS_GROUP);
  update();
}

void Control::setExStyle(uint32_t exstyle) {
  exstyle_ = exstyle;
  update();
}

void Control::setText(const std::string &text) {
  if (text == text_)
    return;
  text_ = text;
  textChanged();
}

void Control::textChanged() { update(); }

uint32_t Control::mnemonic() const { return mnemonicOf(text_); }

void Control::setFont(std::shared_ptr<Font> font) {
  font_ = std::move(font);
  update();
}

std::shared_ptr<Font> Control::fontPtr() const {
  for (const Widget *w = this; w; w = w->parent())
    if (const Control *c = dynamic_cast<const Control *>(w); c && c->font_)
      return c->font_;
  return defaultFontRef();
}

const Font &Control::font() const {
  static std::shared_ptr<Font> none;
  std::shared_ptr<Font> f = fontPtr();
  if (!f) {
    fprintf(stderr, "ui: no font set\n");
    abort();
  }
  return *f;
}

void Control::setDefaultFont(std::shared_ptr<Font> font) { defaultFontRef() = std::move(font); }
std::shared_ptr<Font> Control::defaultFont() { return defaultFontRef(); }

int Control::borderWidth() const {
  int w = 0;
  if (style_ & WS_BORDER)
    w += 1;
  if (exstyle_ & WS_EX_CLIENTEDGE)
    w += 2;
  if (exstyle_ & WS_EX_STATICEDGE)
    w += 1;
  return w;
}

Rect Control::clientRect() const {
  const int b = borderWidth();
  Rect r = rect().inflated(-b, -b);
  if (r.empty())
    return Rect(b, b, b, b);
  const int size = scrollBarSize();
  if (scrollBarShown(SB_VERT))
    r.right = std::max(r.left, r.right - size);
  if (scrollBarShown(SB_HORZ))
    r.bottom = std::max(r.top, r.bottom - size);
  return r;
}

bool Control::scrollBarShown(int bar) const {
  const ScrollBar *b = bar == SB_VERT || bar == SB_HORZ ? bars_[bar] : nullptr;
  return b && b->isVisibleFlag();
}

ScrollInfo Control::scrollInfo(int bar) const {
  const ScrollBar *b = bar == SB_VERT || bar == SB_HORZ ? bars_[bar] : nullptr;
  return b ? b->info() : ScrollInfo();
}

int Control::scrollPos(int bar) const { return scrollInfo(bar).pos; }

void Control::setScrollPos(int bar, int pos) {
  ScrollInfo i = scrollInfo(bar);
  i.pos = pos;
  setScrollInfo(bar, i);
}

void Control::setScrollInfo(int bar, const ScrollInfo &info, bool disable_no_scroll) {
  if (bar != SB_VERT && bar != SB_HORZ)
    return;
  ScrollBar *&b = bars_[bar];
  if (!b) {
    b = new ScrollBar(this, WS_CHILD | (bar == SB_VERT ? SBS_VERT : SBS_HORZ));
    b->setVisible(false);
    b->onScroll = [this, bar](int code, int pos) { scrolled(bar, code, pos); };
  }
  b->setInfo(info);
  const bool show = disable_no_scroll || b->info().min < b->maxPos();
  if (show == b->isVisibleFlag())
    return;
  b->setVisible(show);
  if (show)
    style_ |= bar == SB_VERT ? WS_VSCROLL : WS_HSCROLL;
  else
    style_ &= ~(bar == SB_VERT ? WS_VSCROLL : WS_HSCROLL);
  layoutNonClient();
  update();
  resized();
}

void Control::layoutNonClient() {
  const int bw = borderWidth();
  const Rect inner = rect().inflated(-bw, -bw);
  const int size = scrollBarSize();
  const bool v = scrollBarShown(SB_VERT), h = scrollBarShown(SB_HORZ);
  if (v)
    bars_[SB_VERT]->setGeometry(Rect(inner.right - size, inner.top, inner.right, inner.bottom - (h ? size : 0)));
  if (h)
    bars_[SB_HORZ]->setGeometry(Rect(inner.left, inner.bottom - size, inner.right - (v ? size : 0), inner.bottom));
}

void Control::paint(Canvas &c) {
  paintNonClient(c);
  const Rect client = clientRect();
  const Canvas::State s = c.save();
  c.clip(client);
  c.translate(client.left, client.top);
  paintClient(c, Rect(0, 0, client.width(), client.height()));
  c.restore(s);
}

void Control::paintClient(Canvas &c, const Rect &client) {
  if (has_brush_)
    erase(c, client, 0);
}

void Control::erase(Canvas &c, const Rect &r, Color def) const {
  if (!has_brush_) {
    c.fill(r, def);
    return;
  }
  Brush b = brush_;
  if (b.kind == Brush::Pattern)
    b.origin = b.origin + c.origin();
  c.fill(r, b);
}

void Control::paintNonClient(Canvas &c) {
  Rect r = rect();
  if (style_ & WS_BORDER) {
    c.frame(r, sysColor(COLOR_WINDOWFRAME));
    r = r.inflated(-1, -1);
  }
  if (exstyle_ & WS_EX_STATICEDGE)
    r = c.edge(r, BDR_SUNKENOUTER, BF_RECT);
  if (exstyle_ & WS_EX_CLIENTEDGE)
    r = c.edge(r, EDGE_SUNKEN, BF_RECT);
  // the corner between two scroll bars
  if (scrollBarShown(SB_VERT) && scrollBarShown(SB_HORZ)) {
    const int size = scrollBarSize();
    const Rect corner(r.right - size, r.bottom - size, r.right, r.bottom);
    if (themed())
      themeDarkMarble(c, corner, {corner.left, corner.top});
    else
      c.fill(corner, sysColor(COLOR_BTNFACE));
  }
}

void Control::notify(int code) {
  if (onCommand)
    onCommand(this, code);
}

// Static -----------------------------------------------------------------------------------------

Static::Static(Widget *parent, const std::string &text, uint32_t style, uint32_t exstyle)
    : Control(parent, style, exstyle | (style & SS_SUNKEN ? (uint32_t)WS_EX_STATICEDGE : 0u)) {
  setText(text);
}

void Static::paintClient(Canvas &c, const Rect &r) {
  const uint32_t type = style() & SS_TYPEMASK;
  switch (type) {
  case SS_BLACKRECT: c.fill(r, sysColor(COLOR_3DDKSHADOW)); return;
  case SS_GRAYRECT: c.fill(r, sysColor(COLOR_BTNSHADOW)); return;
  case SS_WHITERECT: c.fill(r, sysColor(COLOR_BTNHIGHLIGHT)); return;
  case SS_BLACKFRAME: c.frame(r, sysColor(COLOR_3DDKSHADOW)); return;
  case SS_GRAYFRAME: c.frame(r, sysColor(COLOR_BTNSHADOW)); return;
  case SS_WHITEFRAME: c.frame(r, sysColor(COLOR_BTNHIGHLIGHT)); return;
  // Windows XP: an etched rectangle two pixels thick and two pixels shorter than the control
  // (MainPage.png: 576 of 578, OptionsKeyboardBlock1.png: 343 of 345, ending in a light pixel; the
  // vertical line by analogy); Wine draws the top and bottom edges over the whole control
  case SS_ETCHEDHORZ:
    c.edge(Rect(r.left, r.top, std::max(r.left, r.right - 2), std::min(r.bottom, r.top + 2)), EDGE_ETCHED, BF_RECT);
    return;
  case SS_ETCHEDVERT:
    c.edge(Rect(r.left, r.top, std::min(r.right, r.left + 2), std::max(r.top, r.bottom - 2)), EDGE_ETCHED, BF_RECT);
    return;
  case SS_ETCHEDFRAME: c.edge(r, EDGE_ETCHED, BF_RECT); return;
  case SS_OWNERDRAW: Control::paintClient(c, r); return;
  case SS_BITMAP:
  case SS_ICON: {
    // STATIC_PaintBitmapfn paints nothing without a bitmap (the keyboard page draws its icons
    // under such statics, OptionsKeyboardBlock1.png); an icon static is filled
    if (image_.empty() && (style() & SS_TYPEMASK) == SS_BITMAP)
      return;
    erase(c, r, sysColor(COLOR_BTNFACE));
    if (image_.empty())
      return;
    if (style() & SS_CENTERIMAGE)
      c.blitAlpha(image_, (r.width() - image_.width()) / 2, (r.height() - image_.height()) / 2);
    else
      c.blitAlpha(image_, 0, 0);
    return;
  }
  default: break;
  }
  unsigned format;
  switch (type) {
  case SS_CENTER: format = DT_CENTER | DT_EXPANDTABS | DT_WORDBREAK; break;
  case SS_RIGHT: format = DT_RIGHT | DT_EXPANDTABS | DT_WORDBREAK; break;
  case SS_SIMPLE: format = DT_LEFT | DT_SINGLELINE; break;
  case SS_LEFTNOWORDWRAP: format = DT_LEFT | DT_EXPANDTABS; break;
  default: format = DT_LEFT | DT_EXPANDTABS | DT_WORDBREAK; break;
  }
  if (style() & SS_NOPREFIX)
    format |= DT_NOPREFIX;
  if (type != SS_SIMPLE) {
    if (style() & SS_CENTERIMAGE)
      format = (format & ~DT_WORDBREAK) | DT_SINGLELINE | DT_VCENTER;
    if ((style() & SS_WORDELLIPSIS) == SS_ENDELLIPSIS)
      format = (format & ~DT_WORDBREAK) | DT_SINGLELINE | DT_END_ELLIPSIS;
  }
  Color color = textColor(sysColor(COLOR_WINDOWTEXT));
  if (type != SS_SIMPLE) {
    erase(c, r, sysColor(COLOR_BTNFACE));
    if (!isEnabled()) {
      // DrawState(DSS_DISABLED): embossed, a highlight copy one pixel right and down under the
      // shadow colored text (the address label of StartNetworkGame.png)
      c.drawText(font(), text(), r.offset(1, 1), format, sysColor(COLOR_BTNHIGHLIGHT));
      color = sysColor(COLOR_BTNSHADOW);
    }
  }
  c.drawText(font(), text(), r, format, color);
}

void Static::activateMnemonic() {
  // the next control in the dialog gets the focus (or is clicked, if a button)
  Widget *p = parent();
  if (!p)
    return;
  const auto &sib = p->children();
  auto it = std::find(sib.begin(), sib.end(), this);
  for (++it; it != sib.end(); ++it) {
    Widget *w = *it;
    if (!w->isVisible() || !w->isEnabled())
      continue;
    if (dynamic_cast<Static *>(w))
      continue;
    if (Button *b = dynamic_cast<Button *>(w); b && b->type() != BS_GROUPBOX) {
      b->activateMnemonic();
      return;
    }
    if (w->focusable()) {
      w->setFocus();
      return;
    }
  }
}

void Static::mouseDown(const MouseEvent &e) {
  if ((style() & SS_NOTIFY) && e.button == MouseButton::Left)
    notify(STN_CLICKED);
}

void Static::mouseDoubleClick(const MouseEvent &e) {
  if ((style() & SS_NOTIFY) && e.button == MouseButton::Left)
    notify(STN_DBLCLK);
}

// Button -----------------------------------------------------------------------------------------

Button::Button(Widget *parent, const std::string &text, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {
  setText(text);
  setFocusable((style & BS_TYPEMASK) != BS_GROUPBOX);
}

bool Button::isCheckBox() const {
  const uint32_t t = type();
  return t == BS_CHECKBOX || t == BS_AUTOCHECKBOX || t == BS_3STATE || t == BS_AUTO3STATE;
}

void Button::setCheckState(int state) {
  if (state == check_)
    return;
  check_ = state;
  // the checked radio button is the tab stop of its group
  if (type() == BS_AUTORADIOBUTTON)
    setTabStop(state == 1);
  update();
}

void Button::setPressed(bool on) {
  if (on == pressed_)
    return;
  pressed_ = on;
  update();
}

void Button::setDefault(bool on) {
  const uint32_t t = type();
  if (t != BS_PUSHBUTTON && t != BS_DEFPUSHBUTTON)
    return;
  setStyle((style() & ~BS_TYPEMASK) | (on ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON));
}

void Button::checkRadioGroup() {
  // BS_AUTORADIOBUTTON: the other radio buttons of the group (WS_GROUP to WS_GROUP) are unchecked
  Widget *p = parent();
  if (!p)
    return;
  const auto &sib = p->children();
  auto self = std::find(sib.begin(), sib.end(), this);
  if (self == sib.end())
    return;
  auto first = self;
  while (first != sib.begin() && !(*first)->groupStart())
    --first;
  for (auto it = first; it != sib.end(); ++it) {
    if (it != first && (*it)->groupStart())
      break;
    if (Button *b = dynamic_cast<Button *>(*it); b && b != this && b->isRadio())
      b->setCheckState(0);
  }
}

void Button::click() {
  switch (type()) {
  case BS_AUTOCHECKBOX: setCheckState(check_ ? 0 : 1); break;
  case BS_AUTO3STATE: setCheckState((check_ + 1) % 3); break;
  case BS_AUTORADIOBUTTON:
    setCheckState(1);
    checkRadioGroup();
    break;
  default: break;
  }
  if (onFeedback)
    onFeedback();
  if (onClick)
    onClick();
  notify(BN_CLICKED);
}

void Button::activateMnemonic() {
  if (type() == BS_GROUPBOX) {
    // like a label: the next control
    Widget *p = parent();
    if (!p)
      return;
    const auto &sib = p->children();
    auto it = std::find(sib.begin(), sib.end(), this);
    for (++it; it != sib.end(); ++it)
      if ((*it)->isVisible() && (*it)->isEnabled() && (*it)->focusable()) {
        (*it)->setFocus();
        return;
      }
    return;
  }
  if (isPush() || isCheckBox() || isRadio()) {
    if (isRadio() || isCheckBox())
      setFocus();
    click();
  }
}

void Button::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left || type() == BS_GROUPBOX)
    return;
  mouse_tracking_ = true;
  setPressed(true);
  if (onPress)
    onPress();
}

void Button::mouseMove(const MouseEvent &e) {
  if (mouse_tracking_)
    setPressed(rect().contains(e.pos));
}

void Button::mouseUp(const MouseEvent &e) {
  if (e.button != MouseButton::Left || !mouse_tracking_)
    return;
  mouse_tracking_ = false;
  const bool inside = rect().contains(e.pos);
  setPressed(false);
  if (inside)
    click();
}

void Button::mouseEnter() {
  hot_ = true;
  update();
}

void Button::mouseLeave() {
  hot_ = false;
  update();
}

void Button::captureLost() {
  mouse_tracking_ = false;
  space_down_ = false;
  setPressed(false);
}

bool Button::keyDown(const KeyEvent &e) {
  if (e.key == VK_SPACE && type() != BS_GROUPBOX) {
    if (!e.repeat) {
      space_down_ = true;
      setPressed(true);
    }
    return true;
  }
  // arrows move between the radio buttons of a group (the dialog manager)
  if (isRadio() && (e.key == VK_UP || e.key == VK_DOWN || e.key == VK_LEFT || e.key == VK_RIGHT)) {
    Widget *p = parent();
    if (!p)
      return false;
    const auto &sib = p->children();
    auto self = std::find(sib.begin(), sib.end(), this);
    auto first = self;
    while (first != sib.begin() && !(*first)->groupStart())
      --first;
    auto last = self + 1;
    while (last != sib.end() && !(*last)->groupStart())
      ++last;
    std::vector<Button *> group;
    for (auto it = first; it != last; ++it)
      if (Button *b = dynamic_cast<Button *>(*it); b && b->isRadio() && b->isVisible() && b->isEnabled())
        group.push_back(b);
    auto me = std::find(group.begin(), group.end(), this);
    if (group.size() < 2 || me == group.end())
      return true;
    const bool back = e.key == VK_UP || e.key == VK_LEFT;
    const size_t i = (size_t)(me - group.begin());
    Button *next = group[back ? (i + group.size() - 1) % group.size() : (i + 1) % group.size()];
    next->setFocus();
    next->click();
    return true;
  }
  return false;
}

bool Button::keyUp(const KeyEvent &e) {
  if (e.key == VK_SPACE && space_down_) {
    space_down_ = false;
    setPressed(false);
    click();
    return true;
  }
  return false;
}

bool Button::charInput(uint32_t cp) {
  // check boxes: + and - (=)
  if (isCheckBox() && (cp == '+' || cp == '=' || cp == '-')) {
    const int want = cp == '-' ? 0 : 1;
    if (check_ != want && (type() == BS_AUTOCHECKBOX || type() == BS_AUTO3STATE)) {
      setCheckState(want);
      if (onClick)
        onClick();
      notify(BN_CLICKED);
    }
    return true;
  }
  return false;
}

unsigned Button::wantedKeys() const { return isRadio() ? (unsigned)WANT_ARROWS : 0u; }

void Button::focusIn() {
  // a focused push button is the default button of the dialog meanwhile
  update();
}

void Button::focusOut() {
  if (space_down_) {
    space_down_ = false;
    setPressed(false);
  }
  update();
}

void Button::drawPushFrame(Canvas &c, Rect r, bool pressed, bool is_default, bool flat) {
  if (is_default) {
    c.frame(r, sysColor(COLOR_WINDOWFRAME));
    r = r.inflated(-1, -1);
  }
  if (flat) {
    c.frame(r, sysColor(COLOR_WINDOWFRAME));
    c.fill(r.inflated(-1, -1), sysColor(COLOR_BTNFACE));
  } else if (pressed && is_default)
    c.edge(r, EDGE_SUNKEN, BF_FLAT | BF_MIDDLE | BF_RECT | BF_SOFT);
  else
    c.edge(r, pressed ? EDGE_SUNKEN : EDGE_RAISED, BF_MIDDLE | BF_RECT | BF_SOFT);
}

void Button::drawDisabledText(Canvas &c, const Font &f, std::string_view s, Rect r, unsigned format) {
  c.drawText(f, s, r.offset(1, 1), format, sysColor(COLOR_BTNHIGHLIGHT));
  c.drawText(f, s, r, format, sysColor(COLOR_BTNSHADOW));
}

void Button::paintPush(Canvas &c, const Rect &client) {
  const bool def = isDefault() || (hasFocus() && type() == BS_PUSHBUTTON);
  const bool down = pressed_ || check_;
  drawPushFrame(c, client, down, def, style() & BS_FLAT);
  Rect rc = def ? client.inflated(-1, -1) : client;
  unsigned format = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
  if (style() & BS_MULTILINE)
    format = DT_CENTER | DT_WORDBREAK;
  const uint32_t h = style() & BS_CENTER;
  if (h == BS_LEFT)
    format = (format & ~DT_CENTER) | DT_LEFT;
  else if (h == BS_RIGHT)
    format = (format & ~DT_CENTER) | DT_RIGHT;
  Rect tr = rc.inflated(-2, -2);
  // a bitmap font centred a pixel up, as in check boxes (OptionsNetwork.png: 21 pixel buttons)
  if (font().isBitmap())
    tr.bottom--;
  if (style() & BS_MULTILINE) {
    Rect calc = tr;
    c.drawText(font(), text(), calc, format | DT_CALCRECT, 0);
    tr.top = tr.top + (tr.height() - calc.height()) / 2;
  }
  if (down)
    tr = tr.offset(1, 1);
  if (isEnabled())
    c.drawText(font(), text(), tr, format, textColor(sysColor(COLOR_BTNTEXT)));
  else
    drawDisabledText(c, font(), text(), tr, format);
  if (hasFocus())
    // buttons paint with the button face as the DC's background color
    c.focusRect(rc.inflated(-2, -2), rgb(0, 0, 0), sysColor(COLOR_BTNFACE));
}

void Button::drawCheckBox(Canvas &c, const Rect &box, int state, bool pressed, bool enabled, bool flat) {
  Rect r = box;
  if (flat) {
    c.frame(r, sysColor(COLOR_BTNSHADOW));
    r = r.inflated(-1, -1);
  } else
    r = c.edge(r, EDGE_SUNKEN, BF_RECT);
  const bool face = pressed || !enabled || state == 2;
  c.fill(r, sysColor(face ? COLOR_BTNFACE : COLOR_WINDOW));
  if (state) {
    // 7x7 check mark
    static const char *check[7] = {"......#", ".....##", "#...###", "##.###.", "#####..", ".###...", "..#...."};
    const Color k = sysColor(!enabled || state == 2 ? COLOR_BTNSHADOW : COLOR_WINDOWTEXT);
    for (int y = 0; y < 7; y++)
      for (int x = 0; x < 7; x++)
        if (check[y][x] == '#')
          c.pixel(r.left + 1 + x, r.top + 1 + y, k);
  }
}

void Button::drawRadio(Canvas &c, const Rect &box, bool checked, bool pressed, bool enabled, bool flat) {
  // 12x12 (S shadow, D dark shadow, L light, H highlight, n inside)
  static const char *circle[12] = {"....SSSS....", "..SSDDDDSS..", ".SDDnnnnDDH.", ".SDnnnnnnLH.", "SDnnnnnnnnLH", "SDnnnnnnnnLH",
                                   "SDnnnnnnnnLH", "SDnnnnnnnnLH", ".SDnnnnnnLH.", ".SLLnnnnLLH.", "..HHLLLLHH..", "....HHHH...."};
  static const char *dot[12] = {"", "", "", "", ".....##", "....####", "....####", ".....##", "", "", "", ""};
  const Color inside = sysColor(pressed || !enabled ? COLOR_BTNFACE : COLOR_WINDOW);
  for (int y = 0; y < 12; y++)
    for (int x = 0; x < 12; x++) {
      Color col;
      switch (circle[y][x]) {
      case 'S': col = sysColor(flat ? COLOR_BTNSHADOW : COLOR_BTNSHADOW); break;
      case 'D': col = sysColor(flat ? COLOR_WINDOW : COLOR_3DDKSHADOW); break;
      case 'L': col = sysColor(flat ? COLOR_WINDOW : COLOR_3DLIGHT); break;
      case 'H': col = sysColor(flat ? COLOR_BTNSHADOW : COLOR_BTNHIGHLIGHT); break;
      case 'n': col = inside; break;
      default: continue;
      }
      c.pixel(box.left + x, box.top + y, col);
    }
  if (checked) {
    const Color k = sysColor(enabled ? COLOR_WINDOWTEXT : COLOR_BTNSHADOW);
    for (int y = 0; y < 12; y++)
      for (int x = 0; dot[y][x]; x++)
        if (dot[y][x] == '#')
          c.pixel(box.left + x, box.top + y, k);
  }
}

Rect Button::textRect(const Rect &client) const {
  // Windows XP: the text starts 5 pixels after the box, for MS Sans Serif (OptionsSound.png) and
  // Comic Sans (DeveloperView.png) alike; Wine uses half the width of a '0'
  const int box = 13;
  const int offset = 5;
  Rect r = client;
  if (style() & BS_LEFTTEXT)
    r.right -= box + offset;
  else
    r.left += box + offset;
  return r;
}

void Button::paintCheck(Canvas &c, const Rect &client) {
  erase(c, client, sysColor(COLOR_BTNFACE));
  const int box_w = 13, box_h = 13;
  Rect box = client;
  if (style() & BS_LEFTTEXT)
    box.left = box.right - box_w;
  else
    box.right = box.left + box_w;
  // vertically centered, rounded down (OptionsSound.png, DeveloperView.png: a pixel below the top
  // of a 15 pixel control), BS_TOP / BS_BOTTOM
  const int delta = client.height() - box_h;
  const uint32_t v = style() & BS_VCENTER;
  if (v == BS_TOP)
    box.top = client.top, box.bottom = box.top + box_h;
  else if (v == BS_BOTTOM)
    box.bottom = client.bottom, box.top = box.bottom - box_h;
  else if (delta > 0) {
    box.top = client.top + delta / 2;
    box.bottom = box.top + box_h;
  } else
    box.top = client.top, box.bottom = box.top + box_h;
  const bool flat = style() & BS_FLAT;
  if (isRadio())
    // the 12 pixel circle a pixel in from the box's left (DeveloperView.png)
    drawRadio(c, box.offset(1, 0), check_ == 1, pressed_, isEnabled(), flat);
  else
    drawCheckBox(c, box, check_, pressed_, isEnabled(), flat);

  Rect tr = textRect(client);
  unsigned format = DT_SINGLELINE | DT_VCENTER;
  // a line of a bitmap font counts a pixel higher: centred as (height - 14) / 2 with MS Sans
  // Serif (OptionsSound.png: at the top of a 15 pixel check box, OptionsGraphics.png a pixel down
  // in a 16 pixel one), the focus rectangle a pixel longer (OptionsKeyboardBlock1.png); Comic Sans
  // (TrueType) is centred in the whole height (StartNetworkGame.png, DeveloperView.png)
  const int extra = font().isBitmap() ? 1 : 0;
  tr.bottom -= extra;
  if (style() & BS_MULTILINE) {
    format = DT_WORDBREAK;
    Rect calc = tr;
    c.drawText(font(), text(), calc, format | DT_CALCRECT, 0);
    tr.top += (tr.height() - calc.height()) / 2;
  }
  const uint32_t h = style() & BS_CENTER;
  if (h == BS_CENTER)
    format |= DT_CENTER;
  else if (h == BS_RIGHT)
    format |= DT_RIGHT;
  if (isEnabled())
    c.drawText(font(), text(), tr, format, textColor(sysColor(COLOR_BTNTEXT)));
  else
    drawDisabledText(c, font(), text(), tr, format); // ScenarioPropertiesLandscape.png
  if (hasFocus() && window()->focusCues() && !text().empty()) {
    // around the text, one pixel out
    Rect calc = tr;
    c.drawText(font(), text(), calc, format | DT_CALCRECT, 0);
    Rect fr = calc;
    if (format & DT_VCENTER) {
      const int hgt = calc.height();
      fr.top = tr.top + (tr.height() - hgt) / 2;
      fr.bottom = fr.top + hgt + extra;
    }
    if (h == BS_CENTER)
      fr = fr.offset((tr.width() - calc.width()) / 2, 0);
    else if (h == BS_RIGHT)
      fr = fr.offset(tr.width() - calc.width(), 0);
    // the DC's background color: WM_CTLCOLORBTN's button face, or the default white when the
    // dialog paints the background (StartNetworkGame.png: the dots over black text are white)
    c.focusRect(fr.inflated(1, 1).intersected(client), rgb(0, 0, 0), transparent() ? rgb(255, 255, 255) : sysColor(COLOR_BTNFACE));
  }
}

void Button::paintGroupBox(Canvas &c, const Rect &client) {
  const Font &f = font();
  Rect frame = client;
  // half the font height down (XP; Wine has a pixel less): OptionsSound.png, the message dialog
  frame.top += f.height() / 2;
  c.edge(frame, EDGE_ETCHED, BF_RECT | (style() & BS_FLAT ? (unsigned)BF_FLAT : 0u));
  if (text().empty())
    return;
  Rect calc(0, 0, client.width() - 14, 0);
  c.drawText(f, text(), calc, DT_SINGLELINE | DT_CALCRECT, 0);
  // a pixel of margin on both sides of the label
  Rect label = Rect::xywh(6, 0, calc.width() + 2, f.height());
  if ((style() & BS_CENTER) == BS_CENTER)
    label = label.offset((client.width() - 12 - label.width()) / 2, 0);
  else if ((style() & BS_CENTER) == BS_RIGHT)
    label = label.offset(client.width() - 12 - label.width(), 0);
  // erased with the brush: a hollow brush leaves the frame line behind the text, as in Windows
  erase(c, label, sysColor(COLOR_BTNFACE));
  const Rect tr(label.left + 1, label.top, label.right - 1, label.bottom);
  if (isEnabled())
    c.drawText(f, text(), tr, DT_SINGLELINE | DT_LEFT, textColor(sysColor(COLOR_WINDOWTEXT)));
  else
    c.drawText(f, text(), tr, DT_SINGLELINE | DT_LEFT, sysColor(COLOR_GRAYTEXT));
}

void Button::paintClient(Canvas &c, const Rect &client) {
  if (type() == BS_OWNERDRAW || onDraw) {
    if (onDraw)
      onDraw(c, *this);
    return;
  }
  if (isCheckBox() || isRadio())
    paintCheck(c, client);
  else if (type() == BS_GROUPBOX)
    paintGroupBox(c, client);
  else
    paintPush(c, client);
}

} // namespace ui
