/* Scroll bars like user32 draws them without visual styles (the arrow buttons of
   DrawFrameControl, a raised thumb and a dithered track), or textured. The same class serves as a scroll bar control (class
   "ScrollBar", SB_CTL) and as the window scroll bars of a control with WS_HSCROLL / WS_VSCROLL. */

#pragma once

#include "Control.h"

namespace ui {

// WM_HSCROLL / WM_VSCROLL codes
enum : int {
  SB_LINEUP = 0,
  SB_LINELEFT = 0,
  SB_LINEDOWN = 1,
  SB_LINERIGHT = 1,
  SB_PAGEUP = 2,
  SB_PAGELEFT = 2,
  SB_PAGEDOWN = 3,
  SB_PAGERIGHT = 3,
  SB_THUMBPOSITION = 4,
  SB_THUMBTRACK = 5,
  SB_TOP = 6,
  SB_LEFT = 6,
  SB_BOTTOM = 7,
  SB_RIGHT = 7,
  SB_ENDSCROLL = 8,
};

// Bars of SetScrollInfo
enum : int { SB_HORZ = 0, SB_VERT = 1, SB_CTL = 2 };

// Scroll bar control styles
enum : uint32_t { SBS_HORZ = 0, SBS_VERT = 1 };

// SM_CXVSCROLL: width of a vertical scroll bar, height of its arrows (17 with the Windows XP
// metrics of the screenshots, 16 in Windows 98)
int scrollBarSize();

// The arrow glyph of DrawFrameControl(DFC_SCROLL) and of the up-down and combo box buttons:
// direction 0 up, 1 down, 2 left, 3 right, centered in r like the Marlett font draws it
void drawScrollArrow(Canvas &c, const Rect &r, int direction, Color color);
// A whole scroll arrow button (DFCS_SCROLL*): raised, or flat and pushed
void drawScrollButton(Canvas &c, const Rect &r, int direction, bool pushed, bool disabled);

// An arrow button in the look of the textured scroll bars (up-down controls, combo boxes too).
// False without a theme.
bool drawTexturedArrowButton(Canvas &c, const Rect &r, int direction, bool pushed, bool disabled);

struct ScrollInfo {
  int min = 0, max = 0;
  int page = 0; // 0: no proportional thumb
  int pos = 0;
};

class ScrollBar : public Control {
public:
  ScrollBar(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | SBS_HORZ);

  bool vertical() const { return style() & SBS_VERT; }

  // SetScrollInfo: the position is clamped to min .. max - page + 1
  void setInfo(const ScrollInfo &info);
  const ScrollInfo &info() const { return info_; }
  void setPos(int pos);
  int pos() const { return info_.pos; }
  // The highest position: max - max(page - 1, 0)
  int maxPos() const;

  // WM_HSCROLL / WM_VSCROLL: the code and, for the thumb codes, the tracked position
  std::function<void(int code, int pos)> onScroll;

  void paintClient(Canvas &c, const Rect &client) override;
  void paintTextured(Canvas &c, const Rect &client);
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override { mouseDown(e); }
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void captureLost() override;
  bool keyDown(const KeyEvent &e) override;
  unsigned wantedKeys() const override { return WANT_ARROWS; }
  ~ScrollBar() override;

private:
  enum Part { None, TopArrow, TopPage, Thumb, BottomPage, BottomArrow };
  struct Layout {
    int length = 0;   // along the bar
    int arrow = 0;    // arrow button size
    int thumb = 0;    // thumb size, 0 without a thumb
    int thumbPos = 0; // thumb start
  };
  Layout layout() const;
  Part hitTest(Point p) const;
  int thumbValue(int pixel) const; // position for a thumb start
  int along(Point p) const { return vertical() ? p.y : p.x; }
  void send(int code, int pos = 0);
  void startRepeat(bool first);
  void stopRepeat();
  void repeat();

  ScrollInfo info_;
  Part pressed_ = None; // the part the mouse went down on
  bool hot_ = false;    // the mouse is over the pressed part
  Point last_mouse_;
  int track_offset_ = 0, track_pos_ = 0; // thumb drag: grab offset, thumb start in pixels
  int track_value_ = 0, track_start_value_ = 0;
  int timer_ = 0;
};

} // namespace ui
