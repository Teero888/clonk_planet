/* Drawing into an image with the semantics of GDI: a translated origin, a clip rectangle, lines
   that leave out their end point, DrawEdge, DrawFocusRect, DrawText. */

#pragma once

#include "Color.h"
#include "Font.h"
#include "Geometry.h"
#include "Image.h"

#include <string_view>

namespace ui {

// DrawEdge
enum : unsigned {
  BDR_RAISEDOUTER = 0x1,
  BDR_SUNKENOUTER = 0x2,
  BDR_RAISEDINNER = 0x4,
  BDR_SUNKENINNER = 0x8,
  EDGE_RAISED = BDR_RAISEDOUTER | BDR_RAISEDINNER,
  EDGE_SUNKEN = BDR_SUNKENOUTER | BDR_SUNKENINNER,
  EDGE_ETCHED = BDR_SUNKENOUTER | BDR_RAISEDINNER,
  EDGE_BUMP = BDR_RAISEDOUTER | BDR_SUNKENINNER,
  BF_LEFT = 0x1,
  BF_TOP = 0x2,
  BF_RIGHT = 0x4,
  BF_BOTTOM = 0x8,
  BF_RECT = 0xF,
  BF_MIDDLE = 0x800,
  BF_SOFT = 0x1000,
  BF_ADJUST = 0x2000,
  BF_FLAT = 0x4000,
  BF_MONO = 0x8000,
};

// DrawFrameControl(DFC_SCROLL)
enum : unsigned {
  DFCS_SCROLLUP = 0x0,
  DFCS_SCROLLDOWN = 0x1,
  DFCS_SCROLLLEFT = 0x2,
  DFCS_SCROLLRIGHT = 0x3,
  DFCS_SCROLLCOMBOBOX = 0x5,
  DFCS_INACTIVE = 0x100,
  DFCS_PUSHED = 0x200,
  DFCS_FLAT = 0x4000,
};

// DrawText
enum : unsigned {
  DT_LEFT = 0x0,
  DT_CENTER = 0x1,
  DT_RIGHT = 0x2,
  DT_VCENTER = 0x4,
  DT_BOTTOM = 0x8,
  DT_WORDBREAK = 0x10,
  DT_SINGLELINE = 0x20,
  DT_EXPANDTABS = 0x40,
  DT_NOCLIP = 0x100,
  DT_EXTERNALLEADING = 0x200,
  DT_CALCRECT = 0x400,
  DT_NOPREFIX = 0x800,
  DT_END_ELLIPSIS = 0x8000,
  DT_HIDEPREFIX = 0x100000,
};

// A Win32 brush: nothing (hollow), a color, or an image repeated from an origin in the target's
// pixels (the brush origin, which in Win32 is relative to the device context's origin)
struct Brush {
  enum Kind { Hollow, Solid, Pattern } kind = Hollow;
  Color color = 0;
  const Image *pattern = nullptr;
  Point origin;
  static Brush hollow() { return {}; }
  static Brush solid(Color c) {
    Brush b;
    b.kind = Solid, b.color = c;
    return b;
  }
  static Brush tiled(const Image *img, Point origin = {0, 0}) {
    Brush b;
    b.kind = Pattern, b.pattern = img, b.origin = origin;
    return b;
  }
};

class Canvas {
public:
  explicit Canvas(Image &target);

  Image &target() { return *target_; }
  // Saved and restored around drawing a widget
  struct State {
    Point origin;
    Rect clip;
  };
  State save() const { return {origin_, clip_}; }
  void restore(const State &s) { origin_ = s.origin, clip_ = s.clip; }
  void translate(int dx, int dy) { origin_ = origin_ + Point(dx, dy); }
  // Intersects the clip rectangle with r (local coordinates)
  void clip(const Rect &r) { clip_ = clip_.intersected(r.offset(origin_)); }
  Rect clipRect() const { return clip_.offset(-origin_.x, -origin_.y); }
  Point origin() const { return origin_; }

  void fill(const Rect &r, Color c);
  void pixel(int x, int y, Color c);
  Color pixelAt(int x, int y) const;
  // Horizontal line [x1, x2), vertical [y1, y2)
  void hline(int x1, int x2, int y, Color c) { fill(Rect(std::min(x1, x2), y, std::max(x1, x2), y + 1), c); }
  void vline(int x, int y1, int y2, Color c) { fill(Rect(x, std::min(y1, y2), x + 1, std::max(y1, y2)), c); }
  // MoveTo(from) LineTo(to): the end point is not drawn
  void line(Point from, Point to, Color c);
  // FrameRect
  void frame(const Rect &r, Color c);
  // CDC::Draw3dRect: top and left in one color, bottom and right (with their corners) in the other
  void frame3d(const Rect &r, Color top_left, Color bottom_right);
  // DrawEdge. Returns the rectangle inside the edge.
  Rect edge(const Rect &r, unsigned edge, unsigned flags);
  // DrawFrameControl(DFC_SCROLL): a raised (pushed: sunken) button with the Marlett arrow
  void scrollButton(const Rect &r, unsigned state);
  // DrawFocusRect with the device context's text and background colors: XORs the even pixels
  // (local x + y) of the border with the text color, the odd ones with the background color
  void focusRect(const Rect &r, Color text = 0xFF000000, Color bk = 0xFFFFFFFF);
  void invert(const Rect &r);
  // 50% pattern of two colors aligned to the local origin (the device context): a on even x + y
  void checker(const Rect &r, Color a, Color b);

  void blit(const Image &img, int x, int y) { blit(img, x, y, img.rect()); }
  void blit(const Image &img, int x, int y, const Rect &src);
  // Leaves out pixels of the key color
  void blitKeyed(const Image &img, int x, int y, const Rect &src, Color key);
  // Blends by the alpha channel
  void blitAlpha(const Image &img, int x, int y, const Rect &src);
  void blitAlpha(const Image &img, int x, int y) { blitAlpha(img, x, y, img.rect()); }
  // StretchBlt in COLORONCOLOR mode: the nearest source pixels; alpha 0 stays transparent
  void stretch(const Image &img, const Rect &dst);
  // Covers r with the image repeated, its top left at origin
  void tile(const Image &img, const Rect &r, Point origin = {0, 0});
  // FillRect: a pattern brush's origin is in target pixels
  void fill(const Rect &r, const Brush &b);

  // TextOut at the top of the cell
  void text(const Font &font, int x, int y, std::string_view s, Color c);
  // DrawText. DT_CALCRECT changes r to the size of the text and draws nothing. Returns the height
  // of the text.
  int drawText(const Font &font, std::string_view s, Rect &r, unsigned format, Color c);
  int drawText(const Font &font, std::string_view s, const Rect &r, unsigned format, Color c) {
    Rect copy = r;
    return drawText(font, s, copy, format & ~DT_CALCRECT, c);
  }

private:
  Image *target_;
  Point origin_;
  Rect clip_;
};

// Text without its mnemonic markers ("&Save" -> "Save", "&&" -> "&")
std::string stripMnemonic(std::string_view s);
// The mnemonic character, lower case, 0 if none
uint32_t mnemonicOf(std::string_view s);

} // namespace ui
