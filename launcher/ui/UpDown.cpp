#include "UpDown.h"
#include "ScrollBar.h"

#include "Canvas.h"
#include "Edit.h"
#include "Window.h"

#include <algorithm>
#include <stdlib.h>

namespace ui {

namespace {
// comctl32's sizes and timings
constexpr int DEFAULT_WIDTH = 16; // the arrow buttons
constexpr int BUDDY_BORDER = 2;   // the part of the buddy's client edge the control draws
constexpr int INITIAL_DELAY = 500;
constexpr int REPEAT_DELAY = 50;
constexpr int AUTOPRESS_DELAY = 250; // a step by key shows the button pressed this long
} // namespace

UpDown::UpDown(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {
  // the buttons do not take the focus: a click focuses the buddy edit
  setFocusable(false);
}

UpDown::~UpDown() { stopTimers(); }

void UpDown::autoBuddy() {
  if (!(style() & UDS_AUTOBUDDY) || !parent())
    return;
  // GetWindow(GW_HWNDPREV): the sibling created before
  const auto &sib = parent()->children();
  auto it = std::find(sib.begin(), sib.end(), this);
  if (it != sib.begin() && it != sib.end())
    setBuddy(dynamic_cast<Control *>(*(it - 1)));
}

bool UpDown::hasBuddyBorder() const {
  return (style() & (UDS_ALIGNLEFT | UDS_ALIGNRIGHT)) && dynamic_cast<Edit *>(buddy_) && (buddy_->exStyle() & WS_EX_CLIENTEDGE);
}

void UpDown::setBuddy(Control *buddy) {
  buddy_ = buddy;
  if (!buddy_)
    return;
  if (style() & (UDS_ALIGNLEFT | UDS_ALIGNRIGHT)) {
    // the buddy makes room for the buttons; the control covers the buddy's edge on that side
    Rect b = buddy_->geometry();
    const Rect orig = b;
    const int w = DEFAULT_WIDTH + (hasBuddyBorder() ? BUDDY_BORDER : 0);
    int x;
    if (style() & UDS_ALIGNLEFT) {
      x = orig.left;
      b.left += DEFAULT_WIDTH;
    } else {
      x = orig.right - w;
      b.right -= DEFAULT_WIDTH;
    }
    buddy_->setGeometry(b);
    setGeometry(Rect(x, orig.top, x + w, orig.bottom));
  }
  if ((style() & UDS_ARROWKEYS))
    if (Edit *e = dynamic_cast<Edit *>(buddy_))
      e->keyFilter = [this](const KeyEvent &k) {
        if (k.mods & (MOD_CONTROL | MOD_ALT) || (k.key != VK_UP && k.key != VK_DOWN))
          return false;
        if (isEnabled())
          keyStep(k.key == VK_UP ? INCR : DECR);
        return true;
      };
}

void UpDown::setRange(int lower, int upper) {
  lower_ = lower;
  upper_ = upper;
}

bool UpDown::inRange(int v) const { return upper_ > lower_ ? v >= lower_ && v <= upper_ : v >= upper_ && v <= lower_; }

void UpDown::setPos(int pos) {
  if (!inRange(pos))
    pos = std::clamp(pos, std::min(lower_, upper_), std::max(lower_, upper_));
  pos_ = pos;
  writeBuddy();
}

int UpDown::pos() {
  readBuddy();
  return pos_;
}

bool UpDown::readBuddy() {
  if (!(style() & UDS_SETBUDDYINT) || !buddy_)
    return false;
  // without the thousands separators; an empty text is 0
  std::string s;
  for (char ch : buddy_->text())
    if (ch != ',')
      s += ch;
  char *end = nullptr;
  const long v = strtol(s.c_str(), &end, 10);
  if (*end || !inRange((int)v))
    return false;
  pos_ = (int)v;
  return true;
}

void UpDown::writeBuddy() {
  if (!(style() & UDS_SETBUDDYINT) || !buddy_)
    return;
  std::string t = std::to_string(pos_);
  if (!(style() & UDS_NOTHOUSANDS) && t.size() > 3) {
    // as comctl32 groups it, the sign counted as a digit
    size_t start = t.size() % 3;
    if (start == 0)
      start = 3;
    std::string g = t.substr(0, start);
    for (size_t i = start; i < t.size(); ++i) {
      if ((i - start) % 3 == 0)
        g += ',';
      g += t[i];
    }
    t = g;
  }
  if (buddy_->text() != t)
    buddy_->setText(t);
}

Rect UpDown::arrowRect(bool incr) const {
  Rect r = rect();
  if (hasBuddyBorder()) {
    if (style() & UDS_ALIGNLEFT)
      r.left += BUDDY_BORDER;
    else
      r.right -= BUDDY_BORDER;
    r = r.inflated(0, -BUDDY_BORDER);
  }
  // two halves; the middle row (column) of an odd size belongs to neither
  if (style() & UDS_HORZ) {
    const int half = r.width() / 2;
    return incr ? Rect(r.right - half, r.top, r.right, r.bottom) : Rect(r.left, r.top, r.left + half, r.bottom);
  }
  const int half = r.height() / 2;
  return incr ? Rect(r.left, r.top, r.right, r.top + half) : Rect(r.left, r.bottom - half, r.right, r.bottom);
}

int UpDown::arrowAt(Point p) const {
  if (arrowRect(true).contains(p))
    return INCR;
  if (arrowRect(false).contains(p))
    return DECR;
  return 0;
}

void UpDown::paintClient(Canvas &c, const Rect &client) {
  c.fill(client, sysColor(COLOR_BTNFACE));
  if (hasBuddyBorder())
    c.edge(rect(), EDGE_SUNKEN, BF_TOP | BF_BOTTOM | ((style() & UDS_ALIGNLEFT) ? BF_LEFT : BF_RIGHT));
  const bool enabled = isEnabled() && (!buddy_ || buddy_->isEnabled());
  const bool horz = style() & UDS_HORZ;
  for (int arrow : {INCR, DECR}) {
    // a held button shows pushed while the mouse is over it
    const bool pushed = pressed_ == arrow && (!tracking_ || mouse_in_ == arrow);
    unsigned state = arrow == INCR ? (horz ? DFCS_SCROLLRIGHT : DFCS_SCROLLUP) : (horz ? DFCS_SCROLLLEFT : DFCS_SCROLLDOWN);
    if (pushed)
      state |= DFCS_PUSHED;
    if (!enabled)
      state |= DFCS_INACTIVE;
    const int direction = arrow == INCR ? (horz ? 3 : 0) : (horz ? 2 : 1);
    if (!drawTexturedArrowButton(c, arrowRect(arrow == INCR), direction, pushed, !enabled))
      c.scrollButton(arrowRect(arrow == INCR), state);
  }
}

int UpDown::increment() const {
  // the last acceleration step the button was held long enough for
  int inc = 1;
  const double held = App::time() - press_time_;
  for (const Accel &a : accel_)
    if (held >= a.seconds)
      inc = a.increment;
  return inc;
}

void UpDown::step(int arrow, int amount) {
  int delta = amount * (arrow == INCR ? 1 : -1) * (upper_ < lower_ ? -1 : 1);
  if (!onDeltaPos || !onDeltaPos(pos_, delta)) {
    // UPDOWN_OffsetVal
    if (!inRange(pos_ + delta)) {
      if (style() & UDS_WRAP)
        delta += (delta < 0 ? -1 : 1) * (upper_ < lower_ ? -1 : 1) * (lower_ - upper_) + (delta < 0 ? 1 : -1);
      else if ((upper_ > lower_ && pos_ + delta > upper_) || (upper_ < lower_ && pos_ + delta < upper_))
        delta = upper_ - pos_;
      else
        delta = lower_ - pos_;
    }
    pos_ += delta;
    if (delta)
      writeBuddy();
  }
  if (onScroll)
    onScroll(pos_);
}

void UpDown::stopTimers() {
  if (timer_)
    App::stopTimer(timer_);
  if (press_timer_)
    App::stopTimer(press_timer_);
  timer_ = press_timer_ = 0;
}

void UpDown::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left || !isEnabled() || (buddy_ && !buddy_->isEnabled()))
    return;
  if (dynamic_cast<Edit *>(buddy_))
    buddy_->setFocus();
  const int arrow = arrowAt(e.pos);
  if (!arrow)
    return;
  stopTimers();
  readBuddy();
  pressed_ = mouse_in_ = arrow;
  tracking_ = true;
  press_time_ = App::time();
  update();
  step(arrow, accel_.empty() ? 1 : accel_[0].increment);
  // held: repeats after a delay, faster with the acceleration steps
  timer_ = App::startTimer(
      INITIAL_DELAY,
      [this] {
        timer_ = App::startTimer(REPEAT_DELAY, [this] {
          if (tracking_ && mouse_in_ == pressed_)
            step(pressed_, increment());
        });
        if (tracking_ && mouse_in_ == pressed_)
          step(pressed_, increment());
      },
      false);
}

void UpDown::mouseMove(const MouseEvent &e) {
  if (!tracking_)
    return;
  const int in = arrowAt(e.pos) == pressed_ ? pressed_ : 0;
  if (in != mouse_in_) {
    mouse_in_ = in;
    update();
  }
}

void UpDown::mouseUp(const MouseEvent &e) {
  if (e.button == MouseButton::Left && tracking_)
    captureLost();
}

void UpDown::mouseLeave() {
  if (tracking_ && mouse_in_) {
    mouse_in_ = 0;
    update();
  }
}

void UpDown::captureLost() {
  // UPDOWN_CancelMode
  stopTimers();
  tracking_ = false;
  pressed_ = mouse_in_ = 0;
  update();
}

void UpDown::enabledChanged() {
  if (!isEnabled() && tracking_)
    captureLost();
  update();
}

void UpDown::keyStep(int arrow) {
  readBuddy();
  if (press_timer_)
    App::stopTimer(press_timer_);
  if (!tracking_) {
    pressed_ = arrow;
    press_time_ = App::time();
    update();
    press_timer_ = App::startTimer(
        AUTOPRESS_DELAY,
        [this] {
          press_timer_ = 0;
          if (!tracking_) {
            pressed_ = 0;
            update();
          }
        },
        false);
  }
  step(arrow, accel_.empty() ? 1 : accel_[0].increment);
}

bool UpDown::keyDown(const KeyEvent &e) {
  if (!(style() & UDS_ARROWKEYS) || (e.key != VK_UP && e.key != VK_DOWN))
    return false;
  if (isEnabled())
    keyStep(e.key == VK_UP ? INCR : DECR);
  return true;
}

} // namespace ui
