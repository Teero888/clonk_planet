#include "Animate.h"
#include "Window.h"

namespace ui {

Animate::Animate(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {}

Animate::~Animate() { stop(); }

void Animate::open(const AnimationClip &clip) {
  stop();
  clip_ = clip;
  frame_ = 0;
  // without ACS_CENTER the control takes the size of the frames
  if (!(style() & ACS_CENTER) && !clip_.strip.empty()) {
    const int b = borderWidth();
    setGeometry(Rect::xywh(geometry().left, geometry().top, clip_.frameWidth() + 2 * b, clip_.strip.height() + 2 * b));
  }
  update();
  if (style() & ACS_AUTOPLAY)
    play(true);
}

void Animate::close() {
  stop();
  clip_ = {};
  frame_ = 0;
  update();
}

void Animate::play(bool repeat) {
  stop();
  repeat_ = repeat;
  frame_ = 0;
  update();
  if (clip_.frames > 1)
    timer_ = App::startTimer(std::max(1, clip_.delay_ms), [this] { step(); });
}

void Animate::stop() {
  if (timer_)
    App::stopTimer(timer_);
  timer_ = 0;
}

void Animate::step() {
  if (frame_ + 1 < clip_.frames) {
    frame_++;
  } else if (repeat_) {
    frame_ = 0;
  } else {
    stop();
    return;
  }
  update();
}

void Animate::paintClient(Canvas &c, const Rect &r) {
  // the background: the brush of WM_CTLCOLORSTATIC (ACS_TRANSPARENT: the parent's background)
  if (!(style() & ACS_TRANSPARENT))
    erase(c, r, sysColor(COLOR_BTNFACE));
  const int fw = clip_.frameWidth(), fh = clip_.strip.height();
  if (fw <= 0 || fh <= 0)
    return;
  // ACS_CENTER: centered, C division (MainPage.png: the 40 x 32 frames at -5, -6 in 29 x 20)
  Point at(r.left, r.top);
  if (style() & ACS_CENTER)
    at = Point(r.left + (r.width() - fw) / 2, r.top + (r.height() - fh) / 2);
  c.blit(clip_.strip, at.x, at.y, Rect::xywh(frame_ * fw, 0, fw, fh));
}

void Animate::mouseDown(const MouseEvent &e) { down_[(int)e.button] = true; }

void Animate::mouseUp(const MouseEvent &e) {
  // WM_LBUTTONUP / WM_RBUTTONUP of the dialog over the control
  const bool was_down = down_[(int)e.button];
  down_[(int)e.button] = false;
  if (was_down && rect().contains(e.pos) && onClick)
    onClick(e.button, e.pos);
}

} // namespace ui
