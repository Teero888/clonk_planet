/* The trackbar of comctl32 5 (class "msctls_trackbar32"), horizontal, classic look: a sunken
   channel and a raised thumb. Geometry from OptionsGraphics.png (a 15 pixel high TBS_BOTH |
   TBS_NOTICKS bar): thumb length h - 6, its width (length / 2) | 1, the channel 4 high and
   length / 4 + 3 in from the sides. */

#pragma once

#include "Control.h"

namespace ui {

// Trackbar styles
enum : uint32_t {
  TBS_AUTOTICKS = 0x1,
  TBS_VERT = 0x2,
  TBS_TOP = 0x4,
  TBS_BOTH = 0x8,
  TBS_NOTICKS = 0x10,
  TBS_ENABLESELRANGE = 0x20,
  TBS_FIXEDLENGTH = 0x40,
  TBS_NOTHUMB = 0x80,
};

// WM_HSCROLL codes
enum : int { TB_LINEUP = 0, TB_LINEDOWN = 1, TB_PAGEUP = 2, TB_PAGEDOWN = 3, TB_THUMBPOSITION = 4, TB_THUMBTRACK = 5, TB_TOP = 6, TB_BOTTOM = 7, TB_ENDTRACK = 8 };

class Trackbar : public Control {
public:
  Trackbar(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_NOTICKS, uint32_t exstyle = 0);

  // TBM_SETRANGE (default 0..100), TBM_SETPOS (clamped)
  void setRange(int min, int max);
  int rangeMin() const { return min_; }
  int rangeMax() const { return max_; }
  void setPos(int pos);
  int pos() const { return pos_; }
  // TBM_SETLINESIZE (1), TBM_SETPAGESIZE (a fifth of the range)
  void setLineSize(int n) { line_ = n; }
  void setPageSize(int n) { page_ = n; }

  // WM_HSCROLL with the code and the position
  std::function<void(int code, int pos)> onScroll;

  Rect channelRect() const;
  Rect thumbRect() const;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  bool keyDown(const KeyEvent &e) override;
  unsigned wantedKeys() const override { return WANT_ARROWS; }
  void captureLost() override;

private:
  int min_ = 0, max_ = 100, pos_ = 0, line_ = 1, page_ = -1;
  bool dragging_ = false;
  int drag_offset_ = 0;
  int page_timer_ = 0;
  int thumbLength() const;
  int thumbWidth() const;
  int physical(int pos) const; // thumb centre of a position
  int logical(int x) const;    // position of a thumb centre
  int pageSize() const { return page_ >= 0 ? page_ : std::max(1, (max_ - min_) / 5); }
  void change(int pos, int code);
};

} // namespace ui
