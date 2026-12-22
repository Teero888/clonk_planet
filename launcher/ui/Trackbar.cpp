#include "Trackbar.h"
#include "Theme.h"

#include "Canvas.h"
#include "Window.h"

#include <algorithm>

namespace ui {

Trackbar::Trackbar(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {}

void Trackbar::setRange(int min, int max) {
  min_ = min;
  max_ = std::max(min, max);
  pos_ = std::clamp(pos_, min_, max_);
  update();
}

void Trackbar::setPos(int pos) {
  pos_ = std::clamp(pos, min_, max_);
  update();
}

int Trackbar::thumbLength() const { return std::max(5, height() - 6); }
int Trackbar::thumbWidth() const { return (thumbLength() / 2) | 1; }

Rect Trackbar::channelRect() const {
  const int inset = thumbLength() / 4 + 3;
  // the channel in the middle of the thumb
  const int top = (height() - thumbLength()) / 2 - 1 + (thumbLength() - 4) / 2;
  return Rect(inset, top, width() - inset, top + 4);
}

int Trackbar::physical(int pos) const {
  // TRACKBAR_ConvertPositionToPhysical: OptionsGraphics.png, 200 of 0..300 in the channel
  // 153..280 has the thumb at 234..239
  const Rect ch = channelRect();
  const int off = thumbWidth() / 2;
  const int w = ch.width() - 2 * off - 1;
  const int range = max_ - min_;
  return ch.left + off + (range > 0 ? w * (pos - min_) / range : 0);
}

int Trackbar::logical(int x) const {
  const Rect ch = channelRect();
  const int off = thumbWidth() / 2;
  const int w = ch.width() - 2 * off - 1;
  const int range = max_ - min_;
  if (w <= 0)
    return min_;
  // the nearest position
  const int v = min_ + ((x - ch.left - off) * range + (x >= ch.left + off ? w / 2 : -w / 2)) / w;
  return std::clamp(v, min_, max_);
}

Rect Trackbar::thumbRect() const {
  const int x = physical(pos_), tw = thumbWidth();
  const int top = (height() - thumbLength()) / 2 - 1;
  return Rect(x - tw / 2, top, x - tw / 2 + tw, top + thumbLength());
}

void Trackbar::paintClient(Canvas &c, const Rect &client) {
  if (!transparent())
    c.fill(client, sysColor(COLOR_BTNFACE));
  if (themed())
    themeDarkMarble(c, channelRect(), {0, 0});
  c.edge(channelRect(), EDGE_SUNKEN, BF_RECT);
  if (themed() && !(style() & TBS_NOTHUMB))
    themeStone(c, thumbRect());
  else if (!(style() & TBS_NOTHUMB))
    c.edge(thumbRect(), EDGE_RAISED, BF_RECT | BF_SOFT | BF_MIDDLE);
  if (hasFocus())
    c.focusRect(client, rgb(0, 0, 0), sysColor(COLOR_BTNFACE));
}

void Trackbar::change(int pos, int code) {
  pos = std::clamp(pos, min_, max_);
  const bool moved = pos != pos_;
  pos_ = pos;
  if (moved)
    update();
  if (onScroll)
    onScroll(code, pos_);
}

void Trackbar::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left || !isEnabled())
    return;
  setFocus();
  const Rect t = thumbRect();
  if (t.contains(e.pos)) {
    dragging_ = true;
    drag_offset_ = e.pos.x - physical(pos_);
    return;
  }
  // a page towards the click, repeated while held
  auto page = [this, x = e.pos.x] {
    const int target = logical(x);
    if (target == pos_)
      return;
    change(target < pos_ ? std::max(target, pos_ - pageSize()) : std::min(target, pos_ + pageSize()), target < pos_ ? TB_PAGEUP : TB_PAGEDOWN);
  };
  page();
  if (page_timer_)
    App::stopTimer(page_timer_);
  page_timer_ = App::startTimer(100, page);
}

void Trackbar::mouseMove(const MouseEvent &e) {
  if (dragging_)
    change(logical(e.pos.x - drag_offset_), TB_THUMBTRACK);
}

void Trackbar::mouseUp(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  const bool was_dragging = dragging_;
  captureLost();
  if (was_dragging && onScroll)
    onScroll(TB_THUMBPOSITION, pos_);
  if (onScroll)
    onScroll(TB_ENDTRACK, pos_);
}

void Trackbar::captureLost() {
  dragging_ = false;
  if (page_timer_)
    App::stopTimer(page_timer_);
  page_timer_ = 0;
}

bool Trackbar::keyDown(const KeyEvent &e) {
  switch (e.key) {
  case VK_LEFT:
  case VK_UP: change(pos_ - line_, TB_LINEUP); break;
  case VK_RIGHT:
  case VK_DOWN: change(pos_ + line_, TB_LINEDOWN); break;
  case VK_PRIOR: change(pos_ - pageSize(), TB_PAGEUP); break;
  case VK_NEXT: change(pos_ + pageSize(), TB_PAGEDOWN); break;
  case VK_HOME: change(min_, TB_TOP); break;
  case VK_END: change(max_, TB_BOTTOM); break;
  default: return false;
  }
  if (onScroll)
    onScroll(TB_ENDTRACK, pos_);
  return true;
}

} // namespace ui
