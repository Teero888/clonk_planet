/* Points, sizes and rectangles with the semantics of Win32 (right and bottom are exclusive), which
   the launcher's drawing and layout code follows. */

#pragma once

#include <algorithm>

namespace ui {

struct Point {
  int x = 0, y = 0;
  Point() = default;
  Point(int x, int y) : x(x), y(y) {}
  Point operator+(Point o) const { return {x + o.x, y + o.y}; }
  Point operator-(Point o) const { return {x - o.x, y - o.y}; }
  bool operator==(Point o) const { return x == o.x && y == o.y; }
  bool operator!=(Point o) const { return !(*this == o); }
};

struct Size {
  int w = 0, h = 0;
  Size() = default;
  Size(int w, int h) : w(w), h(h) {}
  bool operator==(Size o) const { return w == o.w && h == o.h; }
  bool operator!=(Size o) const { return !(*this == o); }
};

struct Rect {
  int left = 0, top = 0, right = 0, bottom = 0;

  Rect() = default;
  Rect(int left, int top, int right, int bottom) : left(left), top(top), right(right), bottom(bottom) {}
  static Rect xywh(int x, int y, int w, int h) { return {x, y, x + w, y + h}; }
  static Rect at(Point p, Size s) { return {p.x, p.y, p.x + s.w, p.y + s.h}; }

  int width() const { return right - left; }
  int height() const { return bottom - top; }
  Size size() const { return {width(), height()}; }
  Point topLeft() const { return {left, top}; }
  bool empty() const { return right <= left || bottom <= top; }
  bool contains(Point p) const { return p.x >= left && p.x < right && p.y >= top && p.y < bottom; }

  Rect intersected(const Rect &o) const {
    Rect r(std::max(left, o.left), std::max(top, o.top), std::min(right, o.right), std::min(bottom, o.bottom));
    return r.empty() ? Rect() : r;
  }
  Rect united(const Rect &o) const {
    if (empty())
      return o;
    if (o.empty())
      return *this;
    return {std::min(left, o.left), std::min(top, o.top), std::max(right, o.right), std::max(bottom, o.bottom)};
  }
  Rect offset(int dx, int dy) const { return {left + dx, top + dy, right + dx, bottom + dy}; }
  Rect offset(Point d) const { return offset(d.x, d.y); }
  // InflateRect: negative values shrink
  Rect inflated(int dx, int dy) const { return {left - dx, top - dy, right + dx, bottom + dy}; }
  Rect inflated(int l, int t, int r, int b) const { return {left - l, top - t, right + r, bottom + b}; }

  bool operator==(const Rect &o) const { return left == o.left && top == o.top && right == o.right && bottom == o.bottom; }
  bool operator!=(const Rect &o) const { return !(*this == o); }
};

} // namespace ui
