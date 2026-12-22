#include "ScrollBar.h"
#include "Theme.h"
#include "Window.h"

#include <algorithm>
#include <memory>

namespace ui {

namespace {

// user32 scroll.c
constexpr int MIN_RECT = 4;     // smallest track that still has arrows of full size
constexpr int MIN_THUMB = 8;    // smallest thumb
constexpr int FIRST_DELAY = 200; // ms before an arrow or page click repeats
constexpr int REPEAT_DELAY = 50;

int mulDiv(int a, int b, int c) {
  if (c == 0)
    return -1;
  const long long p = (long long)a * b;
  return (int)((p >= 0) == (c > 0) ? (p + c / 2) / c : (p - c / 2) / c);
}

} // namespace

int scrollBarSize() { return colorScheme() == ColorScheme::Windows98 ? 16 : 17; }

void drawScrollArrow(Canvas &c, const Rect &r, int direction, Color color) {
  // Marlett's arrows: a triangle half as wide as the square inside the button edge
  const int s = std::min(r.width(), r.height()) - 2;
  int w = s / 2;
  if (!(w & 1))
    w--;
  if (w < 1)
    return;
  const int h = (w + 1) / 2;
  const bool vertical = direction < 2;
  const int bw = vertical ? w : h, bh = vertical ? h : w;
  const int left = r.left + (r.width() - bw + 1) / 2, top = r.top + (r.height() - bh + 1) / 2;
  for (int i = 0; i < h; i++) {
    switch (direction) {
    case 0: c.hline(left + h - 1 - i, left + h + i, top + i, color); break;
    case 1: c.hline(left + i, left + w - i, top + i, color); break;
    case 2: c.vline(left + i, top + h - 1 - i, top + h + i, color); break;
    default: c.vline(left + i, top + i, top + w - i, color); break;
    }
  }
}

bool drawTexturedArrowButton(Canvas &c, const Rect &r, int direction, bool pushed, bool disabled) {
  if (!themed())
    return false;
  if (r.empty())
    return true;
  themeStone(c, r, pushed);
  // the white shadow of the skinned buttons' texts
  const Rect g = pushed ? r.offset(1, 1) : r;
  drawScrollArrow(c, g.offset(1, 1), direction, rgb(255, 255, 255));
  drawScrollArrow(c, g, direction, disabled ? rgb(0x88, 0x88, 0x88) : rgb(0, 0, 0));
  return true;
}

void drawScrollButton(Canvas &c, const Rect &r, int direction, bool pushed, bool disabled) {
  if (drawTexturedArrowButton(c, r, direction, pushed, disabled))
    return;
  if (pushed) {
    // DFCS_PUSHED | DFCS_FLAT: a flat sunken frame, the glyph one pixel down and right
    c.edge(r, EDGE_SUNKEN, BF_RECT | BF_MIDDLE | BF_SOFT | BF_FLAT);
  } else {
    c.edge(r, EDGE_RAISED, BF_RECT | BF_MIDDLE);
  }
  const Rect g = pushed ? r.offset(1, 1) : r;
  if (disabled) {
    drawScrollArrow(c, g.offset(1, 1), direction, sysColor(COLOR_BTNHIGHLIGHT));
    drawScrollArrow(c, g, direction, sysColor(COLOR_BTNSHADOW));
  } else {
    drawScrollArrow(c, g, direction, sysColor(COLOR_BTNTEXT));
  }
}

ScrollBar::ScrollBar(Widget *parent, uint32_t style) : Control(parent, style) {}

ScrollBar::~ScrollBar() { stopRepeat(); }

int ScrollBar::maxPos() const { return info_.max - std::max(info_.page - 1, 0); }

void ScrollBar::setInfo(const ScrollInfo &info) {
  ScrollInfo n = info;
  if (n.max < n.min)
    n.max = n.min;
  n.page = std::clamp(n.page, 0, n.max - n.min + 1);
  info_ = n;
  info_.pos = std::clamp(n.pos, n.min, std::max(n.min, maxPos()));
  update();
}

void ScrollBar::setPos(int pos) {
  ScrollInfo n = info_;
  n.pos = pos;
  setInfo(n);
}

ScrollBar::Layout ScrollBar::layout() const {
  // SCROLL_GetScrollBarRect
  Layout l;
  const Rect r = clientRect();
  l.length = vertical() ? r.height() : r.width();
  const int size = scrollBarSize();
  if (l.length <= 2 * size + MIN_RECT) {
    l.arrow = l.length > MIN_RECT ? (l.length - MIN_RECT) / 2 : 0;
    return l;
  }
  l.arrow = size;
  int pixels = l.length - 2 * size;
  const int range = info_.max - info_.min + 1;
  int thumb = info_.page ? mulDiv(pixels, info_.page, range) : size;
  thumb = std::max(thumb, MIN_THUMB);
  pixels -= thumb;
  if (pixels < 0 || !isEnabled() || maxPos() <= info_.min)
    return l;
  l.thumb = thumb;
  const int max = maxPos();
  l.thumbPos = info_.min >= max ? l.arrow : l.arrow + mulDiv(pixels, info_.pos - info_.min, max - info_.min);
  return l;
}

int ScrollBar::thumbValue(int pixel) const {
  // SCROLL_GetThumbVal
  const Rect r = clientRect();
  const int size = scrollBarSize();
  int pixels = (vertical() ? r.height() : r.width()) - 2 * size;
  if (pixels <= 0)
    return info_.min;
  int thumb = info_.page ? mulDiv(pixels, info_.page, info_.max - info_.min + 1) : size;
  thumb = std::max(thumb, MIN_THUMB);
  if ((pixels -= thumb) <= 0)
    return info_.min;
  const int pos = std::clamp(pixel - size, 0, pixels);
  const int range = info_.page ? info_.max - info_.min - info_.page + 1 : info_.max - info_.min;
  return info_.min + mulDiv(pos, range, pixels);
}

ScrollBar::Part ScrollBar::hitTest(Point p) const {
  const Rect r = clientRect();
  if (!r.contains(p))
    return None;
  const Layout l = layout();
  const int a = along(p) - (vertical() ? r.top : r.left);
  if (a < l.arrow)
    return TopArrow;
  if (a >= l.length - l.arrow)
    return BottomArrow;
  if (!l.thumb)
    return a < l.length / 2 ? TopPage : BottomPage;
  if (a < l.thumbPos)
    return TopPage;
  if (a >= l.thumbPos + l.thumb)
    return BottomPage;
  return Thumb;
}

void ScrollBar::paintTextured(Canvas &c, const Rect &r) {
  const bool v = vertical();
  Layout l = layout();
  if (pressed_ == Thumb && l.thumb)
    l.thumbPos = track_pos_;
  auto span = [&](int from, int to) {
    return v ? Rect(r.left, r.top + from, r.right, r.top + to) : Rect(r.left + from, r.top, r.left + to, r.bottom);
  };
  const bool disabled = !isEnabled() || maxPos() <= info_.min;
  const Color white = rgb(255, 255, 255), gray = rgb(0x88, 0x88, 0x88);
  auto block = [&](const Rect &b, bool down) { themeStone(c, b, down); };
  auto arrow = [&](const Rect &b, int direction, bool down) { drawTexturedArrowButton(c, b, direction, down, disabled); };
  // the track: the darker marble, fixed while the thumb moves, darkened where a page is pressed
  auto track = [&](const Rect &t, bool down) {
    if (t.empty())
      return;
    themeDarkMarble(c, t, {r.left, r.top});
    if (down)
      for (int y = t.top; y < t.bottom; y++)
        for (int x = t.left; x < t.right; x++) {
          const Color p = c.pixelAt(x, y);
          c.pixel(x, y, (p & 0xFF000000) | (((p >> 1) & 0x7F7F7F) + ((p >> 2) & 0x3F3F3F)));
        }
  };
  arrow(span(0, l.arrow), v ? 0 : 2, pressed_ == TopArrow && hot_);
  arrow(span(l.length - l.arrow, l.length), v ? 1 : 3, pressed_ == BottomArrow && hot_);
  if (!l.thumb) {
    track(span(l.arrow, l.length - l.arrow), false);
  } else {
    track(span(l.arrow, l.thumbPos), pressed_ == TopPage && hot_);
    track(span(l.thumbPos + l.thumb, l.length - l.arrow), pressed_ == BottomPage && hot_);
  }
  // the groove's sides
  const Rect groove = span(l.arrow, l.length - l.arrow);
  if (!groove.empty()) {
    if (v) {
      c.vline(groove.left, groove.top, groove.bottom, sysColor(COLOR_BTNSHADOW));
      c.vline(groove.right - 1, groove.top, groove.bottom, white);
    } else {
      c.hline(groove.left, groove.right, groove.top, sysColor(COLOR_BTNSHADOW));
      c.hline(groove.left, groove.right, groove.bottom - 1, white);
    }
  }
  if (!l.thumb)
    return;
  const Rect thumb = span(l.thumbPos, l.thumbPos + l.thumb);
  block(thumb, false);
  if (l.thumb >= 20) {
    // three engraved lines
    const int mid = l.thumbPos + l.thumb / 2;
    for (int k = -4; k <= 4; k += 4) {
      const Rect g = span(mid + k - 1, mid + k);
      if (v) {
        c.hline(g.left + 5, g.right - 5, g.top, gray);
        c.hline(g.left + 5, g.right - 5, g.top + 1, white);
      } else {
        c.vline(g.left, g.top + 5, g.bottom - 5, gray);
        c.vline(g.left + 1, g.top + 5, g.bottom - 5, white);
      }
    }
  }
}

void ScrollBar::paintClient(Canvas &c, const Rect &r) {
  if (themed()) {
    paintTextured(c, r);
    return;
  }
  const bool v = vertical();
  Layout l = layout();
  if (pressed_ == Thumb && l.thumb)
    l.thumbPos = track_pos_;
  auto span = [&](int from, int to) {
    return v ? Rect(r.left, r.top + from, r.right, r.top + to) : Rect(r.left + from, r.top, r.left + to, r.bottom);
  };
  const bool disabled = !isEnabled() || maxPos() <= info_.min;
  drawScrollButton(c, span(0, l.arrow), v ? 0 : 2, pressed_ == TopArrow && hot_, disabled);
  drawScrollButton(c, span(l.length - l.arrow, l.length), v ? 1 : 3, pressed_ == BottomArrow && hot_, disabled);

  // the track: COLOR_SCROLLBAR, or the 50% pattern of 3DFACE and 3DHILIGHT when that is the window
  // color (DEFWND_ControlColor); a pressed page shows the inverted pattern
  const Color face = sysColor(COLOR_3DFACE), light = sysColor(COLOR_3DHILIGHT);
  const bool dither = light == sysColor(COLOR_WINDOW);
  auto track = [&](const Rect &t, bool pressed) {
    if (t.empty())
      return;
    if (dither) {
      if (pressed)
        c.checker(t, face ^ 0xFFFFFF, light ^ 0xFFFFFF);
      else
        c.checker(t, face, light);
    } else {
      const Color s = sysColor(COLOR_SCROLLBAR);
      c.fill(t, pressed ? (s ^ 0xFFFFFF) : s);
    }
  };
  if (!l.thumb) {
    track(span(l.arrow, l.length - l.arrow), false);
    return;
  }
  track(span(l.arrow, l.thumbPos), pressed_ == TopPage && hot_);
  track(span(l.thumbPos + l.thumb, l.length - l.arrow), pressed_ == BottomPage && hot_);
  c.edge(span(l.thumbPos, l.thumbPos + l.thumb), EDGE_RAISED, BF_RECT | BF_MIDDLE);
}

void ScrollBar::send(int code, int pos) {
  if (onScroll)
    onScroll(code, pos);
}

void ScrollBar::startRepeat(bool first) {
  stopRepeat();
  timer_ = App::startTimer(first ? FIRST_DELAY : REPEAT_DELAY, [this] { repeat(); }, false);
}

void ScrollBar::stopRepeat() {
  if (timer_)
    App::stopTimer(timer_);
  timer_ = 0;
}

void ScrollBar::repeat() {
  timer_ = 0;
  if (pressed_ == None || pressed_ == Thumb)
    return;
  // the page parts repeat while the mouse is over the part, which moves with the thumb
  hot_ = hitTest(last_mouse_) == pressed_;
  if (hot_) {
    switch (pressed_) {
    case TopArrow: send(SB_LINEUP); break;
    case BottomArrow: send(SB_LINEDOWN); break;
    case TopPage: send(SB_PAGEUP); break;
    case BottomPage: send(SB_PAGEDOWN); break;
    default: break;
    }
  }
  update();
  startRepeat(false);
}

void ScrollBar::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left || !isEnabled())
    return;
  if (tabStop())
    setFocus();
  last_mouse_ = e.pos;
  pressed_ = hitTest(e.pos);
  hot_ = true;
  switch (pressed_) {
  case TopArrow: send(SB_LINEUP); break;
  case BottomArrow: send(SB_LINEDOWN); break;
  case TopPage: send(SB_PAGEUP); break;
  case BottomPage: send(SB_PAGEDOWN); break;
  case Thumb: {
    const Layout l = layout();
    const int base = vertical() ? clientRect().top : clientRect().left;
    track_offset_ = along(e.pos) - base - l.thumbPos;
    track_pos_ = l.thumbPos;
    track_value_ = track_start_value_ = info_.pos;
    break;
  }
  case None: return;
  }
  if (pressed_ != Thumb)
    startRepeat(true);
  update();
}

void ScrollBar::mouseMove(const MouseEvent &e) {
  last_mouse_ = e.pos;
  if (pressed_ == None)
    return;
  if (pressed_ != Thumb) {
    const bool hot = hitTest(e.pos) == pressed_;
    if (hot != hot_)
      hot_ = hot, update();
    return;
  }
  // the thumb follows the mouse; too far away from the bar it jumps back
  const Rect r = clientRect();
  const int w = vertical() ? r.width() : r.height();
  const Rect near = vertical() ? Rect(r.left - 8 * w, r.top - 2 * w, r.right + 8 * w, r.bottom + 2 * w)
                               : Rect(r.left - 2 * w, r.top - 8 * w, r.right + 2 * w, r.bottom + 8 * w);
  const Layout l = layout();
  const int base = vertical() ? r.top : r.left;
  int value = 0, pos = 0;
  if (near.contains(e.pos)) {
    pos = std::clamp(along(e.pos) - base - track_offset_, l.arrow, std::max(l.arrow, l.length - l.arrow - l.thumb));
    value = thumbValue(along(e.pos) - base - track_offset_);
  } else {
    value = track_start_value_;
    const int max = maxPos();
    const int pixels = l.length - 2 * l.arrow - l.thumb;
    pos = info_.min >= max ? l.arrow : l.arrow + mulDiv(pixels, value - info_.min, max - info_.min);
  }
  if (pos != track_pos_)
    track_pos_ = pos, update();
  if (value != track_value_) {
    track_value_ = value;
    send(SB_THUMBTRACK, value);
  }
}

void ScrollBar::mouseUp(const MouseEvent &e) {
  if (e.button != MouseButton::Left || pressed_ == None)
    return;
  const Part part = pressed_;
  pressed_ = None;
  hot_ = false;
  stopRepeat();
  if (part == Thumb)
    send(SB_THUMBPOSITION, track_value_);
  send(SB_ENDSCROLL);
  update();
}

void ScrollBar::captureLost() {
  if (pressed_ == None)
    return;
  const Part part = pressed_;
  pressed_ = None;
  hot_ = false;
  stopRepeat();
  if (part == Thumb)
    send(SB_THUMBPOSITION, track_value_);
  send(SB_ENDSCROLL);
  update();
}

bool ScrollBar::keyDown(const KeyEvent &e) {
  // a focused scroll bar control (SB_CTL)
  const bool v = vertical();
  switch (e.key) {
  case VK_UP: if (!v) return false; send(SB_LINEUP); break;
  case VK_DOWN: if (!v) return false; send(SB_LINEDOWN); break;
  case VK_LEFT: if (v) return false; send(SB_LINEUP); break;
  case VK_RIGHT: if (v) return false; send(SB_LINEDOWN); break;
  case VK_PRIOR: send(SB_PAGEUP); break;
  case VK_NEXT: send(SB_PAGEDOWN); break;
  case VK_HOME: send(SB_TOP); break;
  case VK_END: send(SB_BOTTOM); break;
  default: return false;
  }
  send(SB_ENDSCROLL);
  return true;
}

} // namespace ui
