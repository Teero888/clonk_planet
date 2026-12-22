/* The up-down control of comctl32 5 (class "msctls_updown32"): two arrow buttons that step a
   value in a range, optionally shown in a buddy edit. Geometry measured on Windows XP
   (StartNetworkGame.png, OptionsProgram.png, PlayerProperties.png): aligned to an edit with a
   client edge it is 18 pixels wide and draws the edge's top, bottom and right part, the buttons
   share the height with a button face row between them when it is odd. */

#pragma once

#include "Control.h"

#include <vector>

namespace ui {

// Up-down styles
enum : uint32_t {
  UDS_WRAP = 0x1,
  UDS_SETBUDDYINT = 0x2,
  UDS_ALIGNRIGHT = 0x4,
  UDS_ALIGNLEFT = 0x8,
  UDS_AUTOBUDDY = 0x10,
  UDS_ARROWKEYS = 0x20,
  UDS_HORZ = 0x40,
  UDS_NOTHOUSANDS = 0x80,
  UDS_HOTTRACK = 0x100,
};

class UpDown : public Control {
public:
  UpDown(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | UDS_ALIGNRIGHT | UDS_SETBUDDYINT | UDS_ARROWKEYS, uint32_t exstyle = 0);
  ~UpDown() override;

  // UDS_AUTOBUDDY: the control created before this one (call after the geometry is set)
  void autoBuddy();
  // UDM_SETBUDDY: with UDS_ALIGNLEFT / UDS_ALIGNRIGHT the buddy is narrowed and the control placed
  // at its side; an edit gets the arrow keys with UDS_ARROWKEYS
  void setBuddy(Control *buddy);
  Control *buddy() const { return buddy_; }

  // UDM_SETRANGE32 (the default range is 100 to 0: up counts down)
  void setRange(int lower, int upper);
  int lower() const { return lower_; }
  int upper() const { return upper_; }
  // UDM_SETPOS32: clamped to the range; the buddy shows it with UDS_SETBUDDYINT
  void setPos(int pos);
  // UDM_GETPOS32: the buddy's number, if valid, with UDS_SETBUDDYINT
  int pos();

  struct Accel {
    int seconds, increment;
  };
  // UDM_SETACCEL: the step after the button was held for some seconds
  void setAccel(std::vector<Accel> accel) { accel_ = std::move(accel); }

  // UDN_DELTAPOS before a step: may change the delta; true prevents the step
  std::function<bool(int pos, int &delta)> onDeltaPos;
  // WM_VSCROLL / WM_HSCROLL (SB_THUMBPOSITION) after every step, changed or not
  std::function<void(int pos)> onScroll;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override { mouseDown(e); }
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseLeave() override;
  bool keyDown(const KeyEvent &e) override;
  void captureLost() override;
  void enabledChanged() override;

  // The button rectangles (local)
  Rect arrowRect(bool incr) const;

private:
  enum { INCR = 1, DECR = 2 };
  Control *buddy_ = nullptr;
  int lower_ = 100, upper_ = 0, pos_ = 0;
  std::vector<Accel> accel_ = {{0, 1}, {2, 5}, {5, 20}};
  int pressed_ = 0;   // the button held down (mouse) or stepped (key)
  int mouse_in_ = 0;  // the button under the mouse
  bool tracking_ = false;
  int timer_ = 0, press_timer_ = 0;
  double press_time_ = 0;

  bool hasBuddyBorder() const;
  bool inRange(int v) const;
  bool readBuddy();
  void writeBuddy();
  void step(int arrow, int amount);
  int increment() const;
  int arrowAt(Point p) const;
  void stopTimers();
  void keyStep(int arrow);
};

} // namespace ui
