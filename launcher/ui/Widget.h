/* The widget tree. A widget has a rectangle in its parent, paints itself with a Canvas in local
   coordinates (its children are painted over it) and receives input in local coordinates. Parents
   own their children. Behavior follows the Win32 controls the original launcher used: focus moves
   with Tab between tab stops, unhandled keys go to the parent, a mouse press captures the mouse
   until the button is released. */

#pragma once

#include "Canvas.h"
#include "Geometry.h"

#include <functional>
#include <stdint.h>
#include <string>
#include <vector>

namespace ui {

class Window;

enum class MouseButton { Left, Right, Middle };

enum : unsigned { MOD_SHIFT = 1, MOD_CONTROL = 2, MOD_ALT = 4 };

struct MouseEvent {
  Point pos;          // local coordinates
  MouseButton button; // the button pressed or released
  unsigned mods = 0;
  bool left_down = false, right_down = false; // buttons held during a move
};

// Windows virtual key codes, which the original's settings and hotkey controls use
enum Key : int {
  VK_BACK = 0x08,
  VK_TAB = 0x09,
  VK_RETURN = 0x0D,
  VK_SHIFT = 0x10,
  VK_CONTROL = 0x11,
  VK_MENU = 0x12,
  VK_PAUSE = 0x13,
  VK_CAPITAL = 0x14,
  VK_ESCAPE = 0x1B,
  VK_SPACE = 0x20,
  VK_PRIOR = 0x21,
  VK_NEXT = 0x22,
  VK_END = 0x23,
  VK_HOME = 0x24,
  VK_LEFT = 0x25,
  VK_UP = 0x26,
  VK_RIGHT = 0x27,
  VK_DOWN = 0x28,
  VK_SNAPSHOT = 0x2C,
  VK_INSERT = 0x2D,
  VK_DELETE = 0x2E,
  VK_LWIN = 0x5B,
  VK_RWIN = 0x5C,
  VK_APPS = 0x5D,
  VK_NUMPAD0 = 0x60, // .. VK_NUMPAD9 = 0x69
  VK_MULTIPLY = 0x6A,
  VK_ADD = 0x6B,
  VK_SUBTRACT = 0x6D,
  VK_DECIMAL = 0x6E,
  VK_DIVIDE = 0x6F,
  VK_F1 = 0x70, // .. VK_F24 = 0x87
  VK_F2 = 0x71,
  VK_F3 = 0x72,
  VK_F4 = 0x73,
  VK_F5 = 0x74,
  VK_F6 = 0x75,
  VK_F7 = 0x76,
  VK_F8 = 0x77,
  VK_F9 = 0x78,
  VK_F10 = 0x79,
  VK_F11 = 0x7A,
  VK_F12 = 0x7B,
  VK_NUMLOCK = 0x90,
  VK_SCROLL = 0x91,
  VK_LSHIFT = 0xA0,
  VK_RSHIFT = 0xA1,
  VK_LCONTROL = 0xA2,
  VK_RCONTROL = 0xA3,
  VK_LMENU = 0xA4,
  VK_RMENU = 0xA5,
  VK_OEM_1 = 0xBA, // ;
  VK_OEM_PLUS = 0xBB,
  VK_OEM_COMMA = 0xBC,
  VK_OEM_MINUS = 0xBD,
  VK_OEM_PERIOD = 0xBE,
  VK_OEM_2 = 0xBF, // /
  VK_OEM_3 = 0xC0, // `
  VK_OEM_4 = 0xDB, // [
  VK_OEM_5 = 0xDC, // backslash
  VK_OEM_6 = 0xDD, // ]
  VK_OEM_7 = 0xDE, // '
  VK_OEM_102 = 0xE2,
};

struct KeyEvent {
  int key = 0;       // virtual key code; letters and digits are their upper case ASCII
  int scancode = 0;  // PC set 1 scan code (0x100 added for extended keys), 0 if unknown
  unsigned mods = 0;
  bool repeat = false;
};

enum class Cursor { Arrow, IBeam, Hand, Wait, Cross, SizeWE, SizeNS, No, Custom };

class Widget {
public:
  explicit Widget(Widget *parent = nullptr);
  virtual ~Widget();
  Widget(const Widget &) = delete;
  Widget &operator=(const Widget &) = delete;

  Widget *parent() const { return parent_; }
  const std::vector<Widget *> &children() const { return children_; }
  // Moves the widget to a new parent, on top of its siblings
  void setParent(Widget *parent);
  Window *window() const;

  const Rect &geometry() const { return geometry_; }
  Rect rect() const { return {0, 0, geometry_.width(), geometry_.height()}; }
  int width() const { return geometry_.width(); }
  int height() const { return geometry_.height(); }
  Point pos() const { return geometry_.topLeft(); }
  void setGeometry(const Rect &r);
  void move(Point p) { setGeometry(Rect::at(p, geometry_.size())); }
  void resize(Size s) { setGeometry(Rect::at(geometry_.topLeft(), s)); }

  // Visible flag of the widget alone; isVisible also checks the parents
  void setVisible(bool visible);
  void show() { setVisible(true); }
  void hide() { setVisible(false); }
  bool isVisibleFlag() const { return visible_; }
  bool isVisible() const;
  void setEnabled(bool enabled);
  bool isEnabledFlag() const { return enabled_; }
  bool isEnabled() const;

  // The control id of the dialog template
  int id() const { return id_; }
  void setId(int id) { id_ = id; }
  Widget *findChild(int id) const;

  // Z order: children later in the list are on top
  void raise();
  void lower();

  // WS_TABSTOP
  void setTabStop(bool on) { tab_stop_ = on; }
  bool tabStop() const { return tab_stop_; }
  // Whether the widget takes the focus at all (by click or Tab)
  void setFocusable(bool on) { focusable_ = on; }
  bool focusable() const { return focusable_; }
  void setFocus();
  bool hasFocus() const;
  // WS_GROUP: starts a group of radio buttons (arrow keys move inside a group)
  void setGroupStart(bool on) { group_start_ = on; }
  bool groupStart() const { return group_start_; }

  void setCursor(Cursor c) { cursor_ = c; }
  virtual Cursor cursor() const { return cursor_; }
  void setToolTip(const std::string &text) { tooltip_ = text; }
  // The tool tip for a point. at: its corner instead of below the mouse
  virtual std::string toolTip(Point local, Point *at) const;
  virtual std::shared_ptr<Font> toolTipFont() const { return nullptr; }

  // Mnemonic of the widget's text (&x), lower case, 0 for none
  virtual uint32_t mnemonic() const { return 0; }
  // Alt+mnemonic: a button clicks, a label focuses the next control
  virtual void activateMnemonic() { setFocus(); }

  // Repaint (the whole window is redrawn when it next presents)
  void update();

  Point mapToWindow(Point p) const;
  Point mapFromWindow(Point p) const;
  Point mapTo(const Widget *other, Point p) const { return other->mapFromWindow(mapToWindow(p)); }
  // The visible, topmost descendant (or this) at a local point; null outside
  Widget *childAt(Point p);
  // HTTRANSPARENT: the mouse goes to what is below (the children still get it)
  virtual bool mouseTransparent() const { return false; }

  // Painting: the canvas has the origin at the widget's top left and is clipped to it
  virtual void paint(Canvas &c);
  // Painted after the children
  virtual void paintOverlay(Canvas &) {}
  // The widget, its visible children and its overlay
  void paintTree(Canvas &c);

  // Input. Mouse positions are local. Keys return whether they were handled; unhandled keys go
  // to the parent.
  virtual void mouseDown(const MouseEvent &) {}
  virtual void mouseUp(const MouseEvent &) {}
  virtual void mouseDoubleClick(const MouseEvent &e) { mouseDown(e); }
  virtual void mouseMove(const MouseEvent &) {}
  virtual void mouseWheel(Point, int /*delta, 120 per notch, positive away from the user*/) {}
  virtual void mouseEnter() {}
  virtual void mouseLeave() {}
  virtual bool keyDown(const KeyEvent &) { return false; }
  virtual bool keyUp(const KeyEvent &) { return false; }
  virtual bool charInput(uint32_t /*codepoint*/) { return false; }
  // Whether Tab, Enter, arrows or Escape go to this widget first (WM_GETDLGCODE)
  enum : unsigned { WANT_TAB = 1, WANT_RETURN = 2, WANT_ARROWS = 4, WANT_ESCAPE = 8, WANT_CHARS = 16 };
  virtual unsigned wantedKeys() const { return 0; }
  virtual void focusIn() { update(); }
  virtual void focusOut() { update(); }
  virtual void resized() {}
  // Before resized: a control places its window scroll bars
  virtual void layoutNonClient() {}
  // Mouse capture lost while a button was held (another window, Escape, a popup)
  virtual void captureLost() {}
  virtual void enabledChanged() { update(); }
  virtual void visibilityChanged() {}

  // Files dropped from outside (paths in UTF-8)
  virtual bool filesDropped(Point, const std::vector<std::string> &) { return false; }

private:
  friend class Window;
  Widget *parent_ = nullptr;
  std::vector<Widget *> children_;
  Rect geometry_;
  bool visible_ = true, enabled_ = true;
  bool tab_stop_ = false, focusable_ = false, group_start_ = false;
  int id_ = 0;
  Cursor cursor_ = Cursor::Arrow;
  std::string tooltip_;
};

} // namespace ui
